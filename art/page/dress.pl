#!/usr/bin/perl
# Dresses the description of a NEXUS_PAGE.txt with the family's page images (art/page/<mod>/ in BannerLoot):
#   - each main section title ([size=5] gold, and the gold [size=4] "Requirements" / "The family") becomes a header image;
#   - the [line] just before such a title goes (the header carries its own ornament), the others become the divider;
#   - the strengths image comes right after the opening story (the second [line]).
# Prints the headers to draw, one per line: "slug|TITLE". Run once per page (it skips a page already dressed).
use strict; use warnings; use utf8;
binmode STDOUT, ':utf8';
my ($file, $mod) = @ARGV;
my $base = "https://raw.githubusercontent.com/Narziel/BannerLoot/main/art/page/$mod";
open my $in, '<:utf8', $file or die $!; local $/; my $t = <$in>; close $in;
if (index($t, "art/page/$mod/") >= 0) { die "$file: already dressed\n"; }
my $start = index($t, 'DESCRIPTION (champ principal');
my $end = index($t, "\n---------------------------------------------------------------------\n", $start + 200);
my $d = substr($t, $start, $end - $start);

my (%seen, @titles);
my $img = sub { "[center][img]$base/$_[0].png[/img][/center]" };
my $head = sub {
	my $title = shift;
	(my $slug = lc $title) =~ s/[^a-z0-9]+/-/g; $slug =~ s/^-|-$//g;
	push @titles, "$slug|" . uc($title) unless $seen{$slug}++;
	return $img->("h-$slug");
};
# The strengths after the opening story: the second [line] of the description.
my $n = 0;
$d =~ s/^\[line\]$/++$n == 2 ? $img->('features') . "\n\n" . $img->('divider') : '[line]'/gem;
# Section titles (not the "Not any more." punch line).
$d =~ s/\[size=5\]\[color=#e6b65c\]\[b\](?!Not any more)(.+?)\[\/b\]\[\/color\]\[\/size\]/$head->($1)/ge;
$d =~ s/\[size=4\]\[color=#e6b65c\]\[b\](Requirements|The family)\[\/b\]\[\/color\]\[\/size\]/$head->($1)/ge;
# A [line] right before a header image goes; the others become the divider.
$d =~ s/\[line\]\n\n(\[center\]\[img\]\Q$base\E\/h-)/$1/g;
my $div = $img->('divider');
$d =~ s/^\[line\]$/$div/gm;
substr($t, $start, $end - $start) = $d;
open my $out, '>:utf8', $file or die $!; print $out $t; close $out;
print "$_\n" for @titles;
