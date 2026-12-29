# wipes.sh <host_sim> <data> <folder for logs> <python>: the mosaic between places: it closes on the old one and opens on the new one, and the story stays the same
H=$1; D=$2; T=$3; P=$4; V=$D/sdmc/3ds/va11ds/save; bad=0
export VA11_KEEP_SAVES=1 VA11_WIPES=1
save() { mkdir -p $V; rm -f $V/*; printf "VA11DS-SAVE 1\nwhen=1700000000\ndrunk=-1\ntips=0\nearned=0\nfunds=900\nowned=4096\nserved=0\nstage_set=0\nvolume=256\n$1end\n" > $V/slot01.sav; }
mash() { awk -v a=$1 -v s=$2 -v b=$3 'BEGIN{for(i=a;i<=b;i+=s) printf "A@%d ",i}'; }
L="START@1 RIGHT@3 A@5 T@90:160,68"
run() { n=$1; f=$2; shift 2; $H $D $T/sim_wp_$n.log $f "$@" > /dev/null; if grep -q '^MISSING\|^HIDDEN' $T/sim_wp_$n.log; then echo "mosaic: $n: pictures missing or hidden"; bad=1; fi; }
# when the grid is there, and the words on the top screen right after each change
when() { awk '/^F /{f=$2;s=-1} /^S /{s=$2} s==0&&/^R .* ff000000 0.99/&&f!=l{if(f!=l+1){if(l)printf "-%s ",l; printf "%s",f} l=f} END{print "-"l}' $T/sim_wp_$1.log; }
has() { awk -v n=$2 '/^F /{f=$2} f==n&&/^T /' $T/sim_wp_$1.log | grep -q "$3" || { echo "mosaic: $1: no '$3' at $2"; bad=1; }; }
is() { if [ "$2" != "$3" ]; then echo "mosaic: $1: '$2' instead of '$3'"; bad=1; fi; }
said() { awk '/^F /{if(p!=""&&(c==""||index(c,p)!=1)) print p; p=c; c=""; s=-1; next} /^S /{s=$2} s==0&&/^T 8 175 0.40/{x=$0; sub(/^T [^ ]* [^ ]* [^ ]* [^ ]* [^ ]* /,"",x); c=x}' $T/sim_wp_$1.log | grep -v 'playlist:' | uniq; }   # not the jukebox's clock
save "day=5\nclient=1\nstage=0\nphase=2\npointer=0\n"
run home 700 $L A@170 T@190:285,90 B@300 T@400:285,120 B@420 T@450:285,40 START@530
is home "`when home`" "5-75 90-160 190-260 300-370 450-520 530-600"
has home 80 'LIFE BACKUP'; has home 180 'Funds: \$900'; has home 270 'Tap an item'; has home 380 'Funds: \$900'; has home 526 "G'evening"; has home 610 'New Game'
save "day=2\nclient=3\nstage=6\nphase=3\npointer=0\n"; run break 540 $L A@170 A@260 A@330 START@450
is "the break" "`when break`" "5-75 90-160 330-400 450-520"; has break 530 "New Game"; has break 200 'BREAK'; has break 420 'Jill:'
save "day=8\nclient=3\nstage=1\nphase=0\nscript=script8\npointer=20\n"; run call 1000 $L `mash 170 4 990`; said call > $T/wp_1
save "day=8\nclient=3\nstage=1\nphase=0\nscript=script8\npointer=20\n"; unset VA11_WIPES; run plain 1000 $L `mash 170 4 990`; export VA11_WIPES=1; said plain > $T/wp_2
n=`wc -l < $T/wp_1`; m=`wc -l < $T/wp_2`; [ $m -lt $n ] && n=$m; n=$((n-1)); head -n $n $T/wp_1 > $T/wp_3; head -n $n $T/wp_2 | cmp -s - $T/wp_3 && [ $n -gt 20 ] || { echo "mosaic: a call says something else with it ($n lines)"; bad=1; }
$P tests/fired_case.py $D/romfs $V > /dev/null
run over 640 $L D@170:100,119,183,185 D@174:100,119,183,185 D@178:250,119,183,185 T@182:250,223 T@197:250,223 T@212:250,223 `mash 237 4 455`; has over 415 "back to the title"; has over 600 "New Game"
[ $bad = 0 ] && echo "mosaic: title, saves, home, shop, bar, break, calls and game over change with it, and the story is the same OK"
exit $bad
