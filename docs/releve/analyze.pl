#!/usr/bin/perl
# Analyse du relevé : par famille de lieu, coffres posés, leurs listes, partage avec le reste du monde.
use strict; use warnings;
use Storable qw(retrieve);
binmode STDOUT, ':utf8';
my $d = retrieve(shift // 'dump.sto');
my ($rec, $refs) = @$d{qw(rec refs)};

my %kwByEdid;
for my $k (keys %$rec) { my $r = $rec->{$k}; $kwByEdid{$r->{edid}} = $k if $r->{t} eq 'KYWD' && $r->{edid}; }
sub E { my $k = shift; return '?' unless defined $k; my $r = $rec->{$k}; ($r && $r->{edid} ? $r->{edid} : $k) }
sub L { my $k = shift; my $r = $rec->{$k}; my $e = $r && $r->{edid} ? $r->{edid} : '?'; "$e [$k]" }

my %fam = (
  orc       => [ 'LocTypeOrcStronghold' ],
  falmer    => [ 'LocTypeFalmerHive' ],
  vampire   => [ 'LocTypeVampireLair' ],
  forsworn  => [ 'LocTypeForswornCamp' ],
  fort      => [ 'LocTypeMilitaryFort' ],
  milcamp   => [ 'LocTypeMilitaryCamp' ],
  bandit    => [ 'LocTypeBanditCamp' ],
  warlock   => [ 'LocTypeWarlockLair' ],
  hagraven  => [ 'LocTypeHagravenNest' ],
  giant     => [ 'LocTypeGiantCamp' ],
  draugr    => [ 'LocTypeDraugrCrypt' ],
  dwemer    => [ 'LocTypeDwarvenAutomatons' ],
);
my %famkw;
for my $f (keys %fam) { for my $e (@{$fam{$f}}) { if ($kwByEdid{$e}) { $famkw{$kwByEdid{$e}} = $f; } else { warn "mot-clé absent : $e\n"; } } }

# Thalmor : pas de type de lieu ; lieux par EDID
my %famOfLoc;
for my $k (keys %$rec) {
  my $r = $rec->{$k}; next unless $r->{t} eq 'LCTN';
  my %f;
  for (my ($c, $n) = ($k, 0); $c && $rec->{$c} && $n < 10; $c = $rec->{$c}{parent}, $n++) {
    for my $kw (@{$rec->{$c}{kw} // []}) { $f{$famkw{$kw}} = 1 if $famkw{$kw}; }
    last if %f;   # le type le plus proche décide
  }
  $f{thalmor} = 1 if ($r->{edid} // '') =~ /thalmor|northwatch/i;
  $famOfLoc{$k} = [ sort keys %f ] if %f;
}
my %locsByFam; for my $l (keys %famOfLoc) { push @{$locsByFam{$_}}, $l for @{$famOfLoc{$l}}; }

# Cellules -> lieu
my %famOfCell;
for my $k (keys %$rec) { my $r = $rec->{$k}; next unless $r->{t} eq 'CELL' && $r->{loc}; $famOfCell{$k} = $famOfLoc{$r->{loc}} if $famOfLoc{$r->{loc}}; }

# Utilisateurs des listes
my (%lvUsers);
for my $k (keys %$rec) {
  my $r = $rec->{$k};
  if ($r->{t} eq 'LVLI') { for (@{$r->{lvlo} // []}) { push @{$lvUsers{$_->[1]}{lvli}}, $k if $rec->{$_->[1]} && $rec->{$_->[1]}{t} eq 'LVLI'; } }
  elsif ($r->{t} eq 'CONT') { for (@{$r->{cnto} // []}) { push @{$lvUsers{$_->[0]}{cont}}, $k if $rec->{$_->[0]} && $rec->{$_->[0]}{t} eq 'LVLI'; } }
  elsif ($r->{t} eq 'NPC_') {
    $lvUsers{$r->{death}}{npc}++ if $r->{death};
    for (@{$r->{cnto} // []}) { $lvUsers{$_->[0]}{npc}++ if $rec->{$_->[0]} && $rec->{$_->[0]}{t} eq 'LVLI'; }
  }
  elsif ($r->{t} eq 'OTFT') { for (@{$r->{items} // []}) { $lvUsers{$_}{otft}++ if $_ && $rec->{$_} && $rec->{$_}{t} eq 'LVLI'; } }
}

# Références : coffres et équipements posés
my (%contAll, %contFam, %gearFam, %refsPluginFam);
for my $rk (keys %$refs) {
  my ($b, $cell, $pl) = @{$refs->{$rk}};
  my $bt = $rec->{$b}{t};
  if ($bt eq 'CONT') { $contAll{$b}++; }
  my $fs = $famOfCell{$cell} or next;
  for my $f (@$fs) {
    if ($bt eq 'CONT') { $contFam{$f}{$b}++; $refsPluginFam{$f}{$pl}++; }
    else { $gearFam{$f}{$b}++; }
  }
}

my %mat;
sub matOf { my $k = shift; my $r = $rec->{$k} or return '?'; for my $kw (@{$r->{kw} // []}) { my $e = E($kw); return $e if $e =~ /Material/; } return '-'; }

my @show = @ARGV ? @ARGV : qw(orc thalmor falmer vampire forsworn fort milcamp bandit);
for my $f (@show) {
  my @locs = @{$locsByFam{$f} // []};
  printf "\n==================== %s : %d lieux\n", $f, scalar @locs;
  print "  lieux : ", join(', ', map { E($_) } sort { E($a) cmp E($b) } @locs), "\n";
  my $c = $contFam{$f} // {};
  my $tot = 0; $tot += $_ for values %$c;
  printf "  coffres posés : %d références, %d types\n", $tot, scalar keys %$c;
  print "  par plugin : ", join(', ', map { "$_=$refsPluginFam{$f}{$_}" } sort { $refsPluginFam{$f}{$b} <=> $refsPluginFam{$f}{$a} } keys %{$refsPluginFam{$f} // {}}), "\n";
  for my $b (sort { $c->{$b} <=> $c->{$a} } keys %$c) {
    my $r = $rec->{$b};
    my @lv = grep { $rec->{$_->[0]} && $rec->{$_->[0]}{t} eq 'LVLI' } @{$r->{cnto} // []};
    next if !@lv && $c->{$b} < 3;
    printf "   %4d / %4d monde  %s  (gagnant %s)\n", $c->{$b}, $contAll{$b} // 0, L($b), $r->{src};
    for my $e (@lv) {
      my $u = $lvUsers{$e->[0]} // {};
      printf "        x%d %-40s conts=%d lvli=%d npc=%d otft=%d\n", $e->[1], E($e->[0]), scalar @{$u->{cont} // []}, scalar @{$u->{lvli} // []}, $u->{npc} // 0, $u->{otft} // 0;
    }
  }
  my $g = $gearFam{$f} // {};
  my $gt = 0; $gt += $_ for values %$g;
  my %bym; $bym{matOf($_)} += $g->{$_} for keys %$g;
  printf "  équipement posé : %d références ; matériaux : %s\n", $gt, join(', ', map { "$_=$bym{$_}" } sort { $bym{$b} <=> $bym{$a} } keys %bym);
}
