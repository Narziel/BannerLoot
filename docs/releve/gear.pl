use strict; use warnings; use Storable qw(retrieve);
my $d = retrieve('dump.sto'); my ($rec,$refs) = @$d{qw(rec refs)};
my %kw; for (keys %$rec) { $kw{$_} = $rec->{$_}{edid} if $rec->{$_}{t} eq 'KYWD'; }
my %fk = (orc=>'LocTypeOrcStronghold', falmer=>'LocTypeFalmerHive', vampire=>'LocTypeVampireLair', forsworn=>'LocTypeForswornCamp');
my %kwid = reverse %kw;
my $f = shift; my $re = $fk{$f};
my %locs;
for my $k (keys %$rec) { my $r=$rec->{$k}; next unless $r->{t} eq 'LCTN';
  my $ok = ($f eq 'thalmor') ? (($r->{edid}//'') =~ /thalmor|northwatch/i) : 0;
  for (my ($c,$n)=($k,0); !$ok && $c && $rec->{$c} && $n<10; $c=$rec->{$c}{parent},$n++) { $ok = 1 if grep { ($kw{$_}//'') eq ($re//'') } @{$rec->{$c}{kw}//[]}; }
  $locs{$k}=1 if $ok; }
my (%g,%off);
for (values %$refs) { my ($b,$c,$pl)=@$_; next if $rec->{$b}{t} eq 'CONT'; my $cl=$rec->{$c}; next unless $cl && $cl->{loc} && $locs{$cl->{loc}};
  my $m = join('/', grep { /Material/ } map { $kw{$_}//'' } @{$rec->{$b}{kw}//[]}) || '-';
  $g{"$m $rec->{$b}{edid}"}++; $off{$pl =~ /^(skyrim|update|dawnguard|dragonborn|hearthfires)\.esm$/ ? 'officiel' : 'mod'}++; }
print "$f : ", join(', ', map {"$_=$off{$_}"} keys %off), "\n";
printf "  %3d %s\n", $g{$_}, $_ for sort { $g{$b} <=> $g{$a} } keys %g;
