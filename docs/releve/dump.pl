#!/usr/bin/perl
# Relevé en lecture seule : lit les plugins actifs du profil MO2 dans l'ordre de chargement
# et écrit un fichier Storable avec les enregistrements gagnants utiles au relevé des lieux de faction.
use strict; use warnings;
use Compress::Zlib;
use Storable qw(nstore);

my $MO2  = 'G:/Skyrim/Instance MO2';
my $PROF = "$MO2/profiles/TesT";
my $DATA = 'G:/SteamLibrary/steamapps/common/Skyrim Special Edition/Data';
my $OUT  = shift // 'dump.sto';

# --- Plugins actifs dans l'ordre ---
my %active;
open my $pf, '<', "$PROF/plugins.txt" or die;
while (<$pf>) { s/\r?\n//; next if /^#/; $active{lc $1} = 1 if /^\*(.+)$/; }
close $pf;
$active{lc $_} = 1 for qw(Skyrim.esm Update.esm Dawnguard.esm HearthFires.esm Dragonborn.esm);
my @order;
open my $lf, '<', "$PROF/loadorder.txt" or die;
while (<$lf>) { s/\r?\n//; next if /^#/ || $_ eq ''; push @order, $_ if $active{lc $_}; }
close $lf;

# --- Mods actifs, priorité : première ligne de modlist = plus haute ---
my @mods;
open my $mf, '<', "$PROF/modlist.txt" or die;
while (<$mf>) { s/\r?\n//; push @mods, $1 if /^\+(.+)$/; }
close $mf;
sub locate {
    my ($p) = @_;
    return "$MO2/overwrite/$p" if -f "$MO2/overwrite/$p";
    for my $m (@mods) { my $f = "$MO2/mods/$m/$p"; return $f if -f $f; }
    return "$DATA/$p" if -f "$DATA/$p";
    return undef;
}

my %want = map { $_ => 1 } qw(KYWD LCTN CONT LVLI NPC_ OTFT WEAP ARMO CELL WRLD MISC FACT);
my (%rec, %refs, %cellloc, %plugidx);
# %rec{key} = { t=>TYPE, edid=>..., src=>plugin, ... }
# %refs{refkey} = [base, cell]

my ($curPlugin, @masters, $curCell);
sub fkey {
    my ($id) = @_;
    return undef unless $id;
    my $hi = $id >> 24; my $lo = $id & 0xFFFFFF;
    my $p = $hi < @masters ? $masters[$hi] : $curPlugin;
    return lc($p) . '|' . sprintf('%06X', $lo);
}
sub subs {
    my ($d) = @_; my @s; my $o = 0; my $big;
    while ($o + 6 <= length $d) {
        my ($t, $sz) = unpack 'a4 v', substr($d, $o, 6); $o += 6;
        if (defined $big) { $sz = $big; undef $big; }
        if ($t eq 'XXXX') { $big = unpack 'V', substr($d, $o, 4); $o += 4; next; }
        push @s, [$t, substr($d, $o, $sz)]; $o += $sz;
    }
    return @s;
}
sub zstr { my $s = shift; $s =~ s/\0.*//s; $s }

sub parse_record {
    my ($type, $flags, $id, $data) = @_;
    if ($flags & 0x40000) {
        my $u = uncompress(substr($data, 4)); return unless defined $u; $data = $u;
    }
    my $k = fkey($id);
    my $deleted = $flags & 0x20;
    if ($type eq 'REFR') {
        return unless defined $curCell;
        if ($deleted) { delete $refs{$k}; return; }
        for my $s (subs($data)) {
            if ($s->[0] eq 'NAME') {
                my $b = fkey(unpack 'V', $s->[1]);
                my $bt = $rec{$b} ? $rec{$b}{t} : '';
                if ($bt eq 'CONT' || $bt eq 'WEAP' || $bt eq 'ARMO') { $refs{$k} = [ $b, $curCell, lc $curPlugin ]; }
                elsif (exists $refs{$k}) { delete $refs{$k}; }
                last;
            }
        }
        return;
    }
    return if $type eq 'ACHR' || $type eq 'NAVM' || $type eq 'LAND' || $type eq 'PGRE' || $type eq 'PHZD';
    return unless $want{$type};
    my %r = (t => $type, src => $curPlugin);
    $r{src_first} = $rec{$k}{src_first} // $curPlugin;
    my @kw;
    for my $s (subs($data)) {
        my ($t, $v) = @$s;
        if    ($t eq 'EDID') { $r{edid} = zstr($v); }
        elsif ($t eq 'KWDA') { push @kw, map { fkey($_) } unpack 'V*', $v; }
        elsif ($t eq 'PNAM' && $type eq 'LCTN') { $r{parent} = fkey(unpack 'V', $v); }
        elsif ($t eq 'XLCN' && $type eq 'CELL') { $r{loc} = fkey(unpack 'V', $v); }
        elsif ($t eq 'DATA' && $type eq 'CELL') { $r{interior} = (unpack('C', $v) & 1); }
        elsif ($t eq 'CNTO') { my ($i, $c) = unpack 'V l', $v; push @{$r{cnto}}, [fkey($i), $c]; }
        elsif ($t eq 'LVLO') { my ($l, $i, $c) = unpack 'v x2 V v', $v; push @{$r{lvlo}}, [$l, fkey($i), $c]; }
        elsif ($t eq 'LVLD') { $r{none} = unpack 'C', $v; }
        elsif ($t eq 'LVLF') { $r{flags} = unpack 'C', $v; }
        elsif ($t eq 'INAM' && $type eq 'NPC_') { $r{death} = fkey(unpack 'V', $v); }
        elsif ($t eq 'INAM' && $type eq 'OTFT') { $r{items} = [ map { fkey($_) } unpack 'V*', $v ]; }
        elsif ($t eq 'DOFT' && $type eq 'NPC_') { $r{outfit} = fkey(unpack 'V', $v); }
        elsif ($t eq 'SNAM' && $type eq 'NPC_') { my ($f, $rk) = unpack 'V c', $v; push @{$r{fact}}, fkey($f); }
        elsif ($t eq 'DATA' && $type eq 'WEAP') { my ($val) = unpack 'V', $v; $r{value} = $val; }
        elsif ($t eq 'DATA' && $type eq 'ARMO') { my ($val) = unpack 'l', $v; $r{value} = $val; }
        elsif ($t eq 'DATA' && $type eq 'MISC') { my ($val) = unpack 'l', $v; $r{value} = $val; }
        elsif ($t eq 'EITM') { $r{ench} = 1; }
        elsif ($t eq 'CNAM' && $type eq 'ARMO') { $r{tmpl} = fkey(unpack 'V', $v); }
        elsif ($t eq 'CNAM' && $type eq 'WEAP') { $r{tmpl} = fkey(unpack 'V', $v); }
    }
    $r{kw} = \@kw if @kw;
    $r{deleted} = 1 if $deleted;
    if ($type eq 'CELL') { $curCell = $k; }
    $rec{$k} = \%r;
}

sub walk {
    my ($fh, $end, $depth) = @_;
    while (tell($fh) < $end) {
        my $h; read($fh, $h, 24) == 24 or last;
        my ($type, $size) = unpack 'a4 V', $h;
        if ($type eq 'GRUP') {
            my (undef, undef, $label, $gtype) = unpack 'a4 V V l', $h;
            my $gend = tell($fh) - 24 + $size;
            if ($gtype == 0) {
                my $lt = pack 'V', $label;
                unless ($want{$lt}) { seek $fh, $gend, 0; next; }
            }
            if ($gtype == 6) { $curCell = fkey($label); }
            if ($gtype == 7 || $gtype == 1 && 0) { }
            walk($fh, $gend, $depth + 1);
            seek $fh, $gend, 0;
        } else {
            my (undef, undef, $flags, $id) = unpack 'a4 V V V', $h;
            my $data; read($fh, $data, $size);
            parse_record($type, $flags, $id, $data);
        }
    }
}

my $n = 0;
for my $p (@order) {
    my $f = locate($p);
    unless ($f) { warn "introuvable : $p\n"; next; }
    open my $fh, '<:raw', $f or do { warn "ouverture : $f\n"; next; };
    my $h; read($fh, $h, 24);
    my ($t, $sz) = unpack 'a4 V', $h;
    my $hd; read($fh, $hd, $sz);
    @masters = ();
    for my $s (subs($hd)) { push @masters, zstr($s->[1]) if $s->[0] eq 'MAST'; }
    $curPlugin = $p; undef $curCell;
    $plugidx{lc $p} = $n;
    walk($fh, -s $f, 0);
    close $fh;
    $n++;
    print STDERR "$n $p\n" if $n % 50 == 0;
}
nstore { rec => \%rec, refs => \%refs, order => \@order }, $OUT;
print STDERR "fini : $n plugins, ", scalar(keys %rec), " enregistrements, ", scalar(keys %refs), " références\n";
