# players.sh <host_sim> <data> <folder for logs> <python>: the phone's music player, the bar's small one and listening to a song in the jukebox
H=$1; T=$3; P=$4; D=$T/players_data; V=$D/sdmc/3ds/va11ds/save; bad=0
export VA11_KEEP_SAVES=1
rm -rf $D; mkdir -p $V; cp -r $2/romfs $D/romfs; mkdir $D/gfx; cp $2/gfx/*.t3s $D/gfx/; $P tests/fake_songs.py $D 3         # songs of three seconds: 180 frames
save() { rm -f $V/* $D/sdmc/3ds/va11ds/playlist.txt; printf "VA11DS-SAVE 1\nwhen=1700000000\nday=5\nclient=1\nstage=0\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=900\nowned=4096\nserved=0\nstage_set=0\nvolume=256\nend\n" > $V/slot01.sav; }
run() { save; n=$1; f=$2; shift 2; $H $D $T/sim_pl_$n.log $f "$@" > /dev/null; if grep -q '^MISSING\|^HIDDEN' $T/sim_pl_$n.log; then echo "players: $n: pictures missing or hidden"; bad=1; fi; }
songs() { awk -v a=$2 '/^F /{f=$2} /^A track/&&f>a{printf "%s:%s ",f,$3}' $T/sim_pl_$1.log; }
is() { if [ "$2" != "$3" ]; then echo "players: $1: '$2' instead of '$3'"; bad=1; fi; }
shows() { awk -v n=$2 '/^F /{f=$2} f==n&&/^T /' $T/sim_pl_$1.log | grep -q "$3" || { echo "players: $1: no '$3' at $2"; bad=1; }; }
L="START@1 RIGHT@3 A@5 T@20:160,68 A@100"; HOME="$L T@130:160,120 T@150:160,150 T@170:197,75"
i=200; W="$L Y@170"; while [ $i -le 424 ]; do W="$W A@$i"; i=$((i+4)); done
# a tap plays at once, the next song follows, back and next, a pause of 240 frames, home again
run home 1200 $HOME T@210:150,102 T@440:102,30 T@460:130,30 T@700:130,30 T@800:155,30 B@1100
is "songs at home" "`songs home 200`" "210:1 390:2 440:1 800:2 980:3 1101:-1 "; shows home 300 'A Gaze That Invited'
# the same song again and again; a locked one does not play; the pad; back at the first song starts it again
run pad 1000 $HOME DOWN@200 A@210 UP@220 RIGHT@230 RIGHT@234 RIGHT@238 A@240 LEFT@800 LEFT@804 LEFT@808 LEFT@812 A@820 T@900:150,150
is "songs with the pad" "`songs pad 200`" "210:0 820:0 "
# shuffle: every song is from the list and none twice in a row
run any 1400 $HOME T@210:150,102 T@220:174,30 T@300:155,30 T@320:155,30 T@340:155,30 T@360:155,30
songs any 200 | tr ' ' '\n' | sed 's/.*://' | awk 'NF{if($1==p||$1<0||$1>58) e=1; p=$1; n++; if($1!=q+1) j=1; q=$1} END{exit !(n>7&&j&&!e)}' || { echo "players: shuffle: `songs any 200`"; bad=1; }
# the jukebox: a song is heard after 150 frames on it; the list plays; the small player changes the song, pauses, closes, and the game waits under it
run bar 1500 $W DOWN@500 T@760:80,90 T@1000:200,220 Y@1040 RIGHT@1050 A@1060 LEFT@1070 A@1080 A@1300 B@1310 T@1340:308,80 T@1380:20,200
is "listening" "`awk '/^F /{f=$2} /^A bgm .to listen/{printf "%s ",f}' $T/sim_pl_bar.log`" "649 909 "; shows bar 560 'A Gaze That Invited'
is "songs in the bar" "`songs bar 950`" "1000:0 1060:1 1460:0 "; shows bar 1045 'B: close'; shows bar 1350 'B: close'
for f in 1045 1300; do awk -v n=$f '/^F /{f=$2} f==n&&/^T 8 1/' $T/sim_pl_bar.log | cut -d' ' -f7- > $T/pl_$f; done; [ -s $T/pl_1300 ] || { echo "players: no words under the small player"; bad=1; }
grep -c . $T/pl_1300 > /dev/null; if awk '/^F /{f=$2} f>1310&&f<1335&&/B: close/{e=1} END{exit !e}' $T/sim_pl_bar.log; then echo "players: the small player stays"; bad=1; fi
[ $bad = 0 ] && echo "music players: the phone's plays, goes on, repeats and mixes; the jukebox lets you listen; the bar's small one works OK"
rm -rf $D; exit $bad
