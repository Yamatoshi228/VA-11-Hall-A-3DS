# trophies.sh <host_sim> <data> <folder for logs>: earns, on the app's own screens, the trophies that no other test comes across
H=$1; D=$2; T=$3; V=$D/sdmc/3ds/va11ds/save; bad=0
export VA11_KEEP_SAVES=1 VA11_TROPHIES=1
save() { mkdir -p $V; rm -f $V/*; printf "VA11DS-SAVE 1\nwhen=1700000000\ndrunk=-1\ntips=0\nearned=0\nserved=0\nstage_set=0\nvolume=256\n$1end\n" > $V/slot01.sav; }
# run <name> <frames> "<trophies expected besides GAME_START>" <keys...>
run() { n=$1; f=$2; want=$3; shift 3; $H $D $T/sim_tr_$n.log $f START@1 RIGHT@3 A@5 A@8 "$@" > /dev/null
  got=`sed -n 's/^P //p' $T/sim_tr_$n.log | grep -v GAME_START | tr '\n' ' '`
  if [ "$got" != "$want" ] || grep -q '^MISSING\|^HIDDEN' $T/sim_tr_$n.log; then echo "trophies: $n gave '$got' instead of '$want'"; bad=1; fi; }
scene() { save "day=$2\nclient=1\nstage=0\nphase=0\nscript=script$2\npointer=$3\nfunds=100\n"; run $1 $4 "$5" `i=30; while [ $i -lt $4 ]; do echo A@$i; i=$((i+3)); done`; }
ALL="funds=5000\nowned=1073741823\nbills=7\nctx.streamingsong=1\n"
save "day=14\nclient=1\nstage=0\nphase=2\npointer=0\nwall=11\ntable=1\ncamo=925694\n$ALL"; run home 2200 "CHAPTER_3 DEADLINE DISTRACTION ROOM_BUY JUKEBOX CYBERFUNK NANOCAMO "
test `grep -c ' 0.40 ffffffff 0 \(Welcome to Valhalla\|Time to mix drinks\|I feel like\|Focus\|So unnec\|Hit the j\|Cyberf\|Living w\)' $T/sim_tr_home.log` -gt 1900 && test `wc -l < $V/trophies.txt` = 8 || { echo "trophies: not all were announced and kept"; bad=1; }
run home 60 ""                                              # the second time nothing is new, not even the first one
grep -q '^P' $T/sim_tr_home.log && { echo "trophies: earned twice"; bad=1; }
save "day=5\nclient=1\nstage=0\nphase=2\npointer=0\nbills=6\n"; run bills 60 ""
save "day=5\nclient=1\nstage=0\nphase=2\npointer=0\nbills=7\n"
printf 'CHAPTER_1\nCHAPTER_2\nCHAPTER_3\nEND_GAME\nNGPLUS\nRUM_GET\nSEI\nDORO\nDISTRACTION\nBAD_END\nDOROTHY_ENDING\nCURRY_ENDING\nCONCERT_ENDING\nALMA_ENDING\nGOOD_END\nCYBERFUNK\nCREVICE\nRIGHT_WRONG\nFLAWLESS_DAY\nFLAWLESS_GAME\nANNA\nDENKO\nPLAYLIST\nROOM_BUY\nNANOCAMO\nJUKEBOX\nSHOOTER_FIND\nSHOOTER_WIN\n' > $V/trophies.txt
run last 60 "DEADLINE PLATINUM "
scene gift 4 51 500 "RUM_GET "
scene lexi 14 26 500 "LEXI "
scene cat 16 53 500 "TOMCAT "
scene hacker 17 48 500 "JESS "
scene anna 14 33 500 "ANNA "
SHIFT="day=2\nclient=1\nstage=15\nphase=1\npointer=0\nfunds=100\n"
save "${SHIFT}ctx.flawless_chain=15\n"; run month 80 "FLAWLESS_DAY FLAWLESS_GAME " D@12:100,119,183,185 D@15:100,119,183,185 D@18:250,119,183,185 T@24:250,223 T@40:250,223 A@70
save "${SHIFT}ctx.flawless_chain=14\n"; run day 80 "FLAWLESS_DAY " D@12:100,119,183,185 D@15:100,119,183,185 D@18:250,119,183,185 T@24:250,223 T@40:250,223 A@70
save "day=1\nclient=0\nstage=4\nphase=1\npointer=0\nfunds=100\n"; run spike 440 "CREVICE RIGHT_WRONG " D@16:235,126,183,185 D@20:235,126,183,185 D@24:85,186,183,185 D@28:85,186,183,185 D@32:85,186,183,185 D@36:85,186,183,185 T@44:250,223 T@400:250,223 A@420
save "day=5\nclient=1\nstage=0\nphase=2\npointer=0\n"
rm -f $D/sdmc/3ds/va11ds/playlist.txt
FILL=`i=54; while [ $i -le 278 ]; do echo A@$i; i=$((i+4)); done; echo T@310:170,20 T@313:170,20; i=320; while [ $i -lt 364 ]; do echo A@$i; i=$((i+4)); done`      # through the talk to the bar's jukebox; its first slot is emptied
run few 400 "" A@20 Y@24 $FILL Y@380               # eleven are not enough
rm -f $D/sdmc/3ds/va11ds/playlist.txt; save "day=5\nclient=1\nstage=0\nphase=2\npointer=0\n"
run list 400 "PLAYLIST " A@20 Y@24 $FILL A@370 Y@380
rm -f $D/sdmc/3ds/va11ds/playlist.txt
# the list on the title: the button, a tap on a row, the next page, the secret one, back
rm -f $V/*; printf 'SEI\nGOOD_END\n' > $V/trophies.txt
$H $D $T/sim_tr_page.log 120 START@1 T@20:298,18 T@30:100,180 T@40:120,220 T@50:120,220 T@60:100,170 B@80 > /dev/null
awk '/^F /{f=$2} /^T /{l=$0; if(f==25&&l~/Trophies: 3 of 34/)a=1; if(f==35&&l~/Chat behind the bar with/)b=1; if(f==45&&l~/Cozy hell/)c=1; if(f==65&&l~/This one is a secret/)d=1; if(f==65&&l~/Did you miss me/)x=1; if(f==90&&l~/New Game/)e=1} /^MISSING|^HIDDEN/{x=1} END{exit !(a&&b&&c&&d&&e&&!x)}' $T/sim_tr_page.log || { echo "trophies: the list on the title is wrong"; bad=1; }
[ $bad = 0 ] && echo "trophies: rooms, bills, guests, gift, drinks, shifts, the last one and the list OK"
exit $bad
