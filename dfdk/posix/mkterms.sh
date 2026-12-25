#!/bin/sh
# Makes terms.h from the terminal descriptions of this system. Needs infocmp
# of ncurses 6.1 or later. Only to be run to change the list.
#
#   posix/mkterms.sh > posix/terms.h

echo "/* Made by mkterms.sh. The descriptions are from ncurses, see there for the license (MIT). */"
for t in xterm xterm-256color linux vt100 vt102 vt220 screen screen-256color tmux tmux-256color ansi rxvt; do

    info=$(infocmp -Q2 "$t" | grep -v '^#' | tr -d '\n')
    [ -n "$info" ] || { echo "No description of $t" >&2; exit 1; }
    echo "{ \"$t\", \"$info\" },"
done
