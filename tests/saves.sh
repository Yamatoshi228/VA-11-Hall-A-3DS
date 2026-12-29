# saves.sh <host_sim> <data> <folder for logs>: save at home, go to the title, load it there, with buttons and with touch; the title itself never saves
H=$1; D=$2; T=$3; V=$D/sdmc/3ds/va11ds/save; bad=0
export VA11_KEEP_SAVES=1
no() { echo "saves: $1"; bad=1; }
mk() { mkdir -p $V; rm -f $V/*; printf "VA11DS-SAVE 1\nwhen=1700000000\nday=5\nclient=1\nstage=0\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=1234\nowned=4096\nserved=0\nstage_set=0\nvolume=256\nend\n" > $V/slot01.sav; }
run() { n=$1; f=$2; shift 2; $H $D $T/sim_sv_$n.log $f START@1 "$@" > /dev/null; if grep -q '^MISSING\|^HIDDEN' $T/sim_sv_$n.log; then no "$n: pictures missing or hidden"; fi; }
has() { awk -v n=$2 '/^F /{f=$2} f==n&&/^T /' $T/sim_sv_$1.log | grep -q "$3"; }
mk; run keys 160 RIGHT@3 A@5 A@8 A@20 X@30 A@40 R@45 R@48 DOWN@51 DOWN@54 A@57 A@70 START@80 A@90 A@100 R@105 R@108 DOWN@111 DOWN@114 A@120 A@130
test -f $V/slot11.sav && has keys 65 'Your game is saved' && has keys 85 'Settings' && has keys 150 'Funds: \$1234' || no "save and load with buttons"
mk; run touch 160 T@6:240,80 T@12:160,68 T@24:160,120 X@30 T@40:160,106 T@50:200,200 T@60:160,100 T@75:160,60 START@80 T@90:240,80 T@105:200,200 T@115:160,100 T@130:160,120
test -f $V/slot18.sav && has touch 65 'Your game is saved' && has touch 85 'Settings' && has touch 150 'Funds: \$1234' || no "save and load by touch"
for k in B@10 T@10:105,226 T@10:160,226; do              # B, the phone's arrow and its house all close the list
  mk; cp $V/slot01.sav $T/sv_before; run back 20 RIGHT@3 A@5 $k; has back 15 'Settings' || no "$k does not close the list on the title"
  run back2 60 RIGHT@3 A@5 $k T@20:160,106 T@25:160,68 T@30:160,68 A@35; cmp -s $V/slot01.sav $T/sv_before || no "$k: the title wrote over a save"
  run back3 60 RIGHT@3 A@5 B@10 A@20 A@30 A@40; cmp -s $V/slot01.sav $T/sv_before || no "the title wrote over a save"
done
mk; run empty 60 RIGHT@3 A@5 DOWN@10 A@15 A@30; has empty 20 'Nothing to load' && has empty 50 'Settings' || no "an empty slot"
[ $bad = 0 ] && echo "saves: kept at home and loaded from the title, by buttons and by touch; the title only loads OK"
exit $bad
