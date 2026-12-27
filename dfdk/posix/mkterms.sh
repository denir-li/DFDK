#!/bin/sh
# Makes terms.h from the terminal descriptions of this system. Needs infocmp
# of ncurses 6.1 or later. Only to be run to change the list.
#
#   posix/mkterms.sh > posix/terms.h
#
# 由此系統的終端機描述產生 terms.h。需要 ncurses 6.1 以上版本的 infocmp。
# 只有要修改清單時才需要執行。

echo "/* Made by mkterms.sh. The descriptions are from ncurses, see there for the license (MIT). */"
echo "/* 由 mkterms.sh 產生。描述內容來自 ncurses，授權條款請見該專案（MIT）。 */"
for t in xterm xterm-256color linux vt100 vt102 vt220 screen screen-256color tmux tmux-256color ansi rxvt; do

    # Without the comment lines, and all in one line
    # 去除註解行，並合併成一行
    info=$(infocmp -Q2 "$t" | grep -v '^#' | tr -d '\n')
    [ -n "$info" ] || { echo "No description of $t" >&2; exit 1; }
    echo "{ \"$t\", \"$info\" },"
done
