use strict; use warnings; use Storable qw(retrieve);
my $d = retrieve('dump.sto'); my $rec = $d->{rec};
my %by; for (keys %$rec) { my $e = $rec->{$_}{edid}; $by{$e} = $_ if $e && !exists $by{$e}; }
my %cu; for my $k (keys %$rec) { my $r=$rec->{$k}; next unless $r->{t} eq 'CONT'; push @{$cu{$_->[0]}}, $r->{edid}//$k for @{$r->{cnto}//[]}; }
sub E { my $k=shift; return '?' unless $k; $rec->{$k} && $rec->{$k}{edid} ? $rec->{$k}{edid} : $k }
for my $n (@ARGV) {
  my $k = $by{$n} or do { print "$n : absent\n"; next };
  my $r = $rec->{$k};
  printf "%s [%s] winner=%s first=%s none=%s flags=%s\n", $n, $k, $r->{src}, $r->{src_first}, $r->{none}//0, $r->{flags}//0;
  print "   conts: ", join(', ', @{$cu{$k}//[]}), "\n";
  for my $e (@{$r->{lvlo} // []}) { printf "   L%-3d x%d %s (%s)\n", $e->[0], $e->[2], E($e->[1]), $rec->{$e->[1]} ? $rec->{$e->[1]}{src_first} : '?'; }
}
