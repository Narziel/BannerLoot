use strict; use warnings; use Storable qw(retrieve);
my $d = retrieve('dump.sto'); my $rec = $d->{rec}; my $re = shift;
my (%c,%n,%o,%l);
for my $k (keys %$rec) { my $r=$rec->{$k};
  if ($r->{t} eq 'CONT') { $c{$_->[0]}++ for @{$r->{cnto}//[]}; }
  if ($r->{t} eq 'NPC_') { $n{$_->[0]}++ for @{$r->{cnto}//[]}; $n{$r->{death}}++ if $r->{death}; }
  if ($r->{t} eq 'OTFT') { $o{$_}++ for grep {$_} @{$r->{items}//[]}; }
  if ($r->{t} eq 'LVLI') { $l{$_->[1]}++ for @{$r->{lvlo}//[]}; }
}
for my $k (sort { ($rec->{$a}{edid}//'') cmp ($rec->{$b}{edid}//'') } grep { $rec->{$_}{t} eq 'LVLI' && ($rec->{$_}{edid}//'') =~ /$re/i } keys %$rec) {
  printf "%-45s %-28s ent=%-3d cont=%d lvli=%d npc=%d otft=%d  %s\n", $rec->{$k}{edid}, $k, scalar @{$rec->{$k}{lvlo}//[]}, $c{$k}//0, $l{$k}//0, $n{$k}//0, $o{$k}//0, $rec->{$k}{src_first};
}
