use strict; use warnings; use Storable qw(retrieve);
my $d = retrieve('dump.sto'); my ($rec,$refs) = @$d{qw(rec refs)};
my %by; for (keys %$rec) { my $e = $rec->{$_}{edid}; $by{$e} = $_ if $e && !exists $by{$e}; }
for my $n (@ARGV) { my $b = $by{$n}; my %w;
  for (values %$refs) { next unless $_->[0] eq $b; my $c = $rec->{$_->[1]}; my $l = $c && $c->{loc} ? ($rec->{$c->{loc}}{edid}//$c->{loc}) : '(sans lieu: '.($c->{edid}//$_->[1]).')'; $w{$l}++; }
  print "$n : ", join(', ', map {"$_=$w{$_}"} sort keys %w), "\n"; }
