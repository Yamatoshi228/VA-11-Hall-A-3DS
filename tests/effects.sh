# effects.sh <host_sim> <data> <folder for logs>: the small shows of the game: guests that fade in, the mixer, the break screen, what plays when screens open
H=$1; D=$2; T=$3; V=$D/sdmc/3ds/va11ds/save; bad=0
export VA11_KEEP_SAVES=1
save() { mkdir -p $V; rm -f $V/*; printf "VA11DS-SAVE 1\nwhen=1700000000\ndrunk=-1\ntips=0\nearned=0\nserved=0\nstage_set=0\nvolume=256\n$1end\n" > $V/slot01.sav; }
run() { n=$1; f=$2; shift 2; $H $D $T/sim_fx_$n.log $f START@1 RIGHT@3 A@5 A@8 "$@" > /dev/null; if grep -q '^MISSING\|^HIDDEN' $T/sim_fx_$n.log; then echo "effects: $n: pictures missing or hidden"; bad=1; fi; }
pic() { awk -v n="$1" -v f="${2:-0}" '$1=="spr"&&$2==n&&$3==f{print $4" "$5}' $D/romfs/index.txt; }
# at <log> <first frame> <last frame> <sheet and number>: how strongly the picture shows, frame by frame, without repeats
at() { awk -v a=$2 -v b=$3 -v k="$4" '/^F /{f=$2} /^I /&&f>=a&&f<=b&&$2" "$3==k&&$7!=p{printf "%s ",$7; p=$7}' $T/sim_fx_$1.log; }
snd() { awk -v a=$2 -v b=$3 '/^F /{f=$2} /^A sfx/&&f>=a&&f<=b{printf "%s ",$3}' $T/sim_fx_$1.log; }
is() { if [ "$2" != "$3" ]; then echo "effects: $1: '$2' instead of '$3'"; bad=1; fi; }
# Stella comes as a black shape, ears and all, then in colour, and goes the same way; her ears twitch
save "day=4\nclient=1\nstage=2\nphase=0\nscript=script4\npointer=51\nfunds=100\n"; run stella 560
b=`pic stella_spr`; e=`pic stella_ears`
is "Stella comes" "`awk -v k="$b" '/^F /{f=$2;n=0} /^I /&&$2" "$3==k{n++; s=n==1?$7:s"+"$7; r[f]=s} END{for(i=1;i<200;i++) if(r[i]!=p){printf "%s ",r[i]; p=r[i]}}' $T/sim_fx_stella.log`" "0.25 0.50 0.75 1.00 1.00+0.25 1.00+0.50 1.00+0.75 1.00 "
is "her ears" "`at stella 100 200 "$e"`" "1.00 "
test -n "`at stella 230 560 "\`pic stella_ears 1\`"`" || { echo "effects: Stella's ears never move"; bad=1; }
# Dorothy drunk: another body, and steam that does not hide her lips
save "day=2\nclient=1\nstage=2\nphase=0\nscript=script2\npointer=37\nfunds=100\nactor=sprite_doro|185|drunk\n"; run steam 60
is "Dorothy drunk" "`at steam 9 60 "\`pic dorothy_spr_drunk\`"``at steam 9 60 "\`pic dorothy_spr\`"`" "1.00 "
# the mixer: nothing to mix, a drink that fails and cannot be served, reset, one that works and is served
save "day=2\nclient=1\nstage=15\nphase=1\npointer=0\nfunds=100\n"
run mix 330 T@30:258,223 D@40:100,119,183,185 T@80:258,223 T@120:258,223 T@170:258,223 A@172 T@176:107,223 T@199:107,223 D@210:100,119,183,185 D@214:100,119,183,185 D@218:250,119,183,185 T@240:258,223 T@260:258,223 D@200:45,109,46,110 D@204:45,109,46,110 T@310:183,185
is "sounds of mixing" "`snd mix 25 320`" "buttonnoclick addingredient mixdone mixdone buttonnoclick buttonnoclick buttonclick buttonnoclick iceadd buttonnoclick addingredient addingredient addingredient mixdone mixdone glassserve "
is "the red flash" "`at mix 1 79 "\`pic shakerpulse_red\`"`" "1.00 0.90 0.80 0.70 0.60 0.50 0.40 0.30 0.20 0.10 "
is "the blue flash" "`at mix 217 239 "\`pic shakerpulse_blue\`" | cut -c1-15`" "1.00 0.90 0.80 "
is "the white flash" "`at mix 175 199 "\`pic shakerpulse_white\`" | cut -c1-15`" "1.00 0.90 0.80 "
test -n "`at mix 119 165 "\`pic failtext\`"`" && test -z "`at mix 119 165 "\`pic successtext\`"`" && test -n "`at mix 259 305 "\`pic successtext\`"`" || { echo "effects: the word about the drink"; bad=1; }
is "served" "`grep -c '^T .*Served: Sugar Rush' $T/sim_fx_mix.log | sed 's/^[1-9][0-9]*$/yes/'` `awk '/^F /{f=$2} /Served/{print (f>=310)?"late":"early"; exit}' $T/sim_fx_mix.log`" "yes late"
save "day=2\nclient=1\nstage=1\nphase=1\npointer=0\nfunds=100\n"
run pay 140 D@20:100,119,183,185 D@24:100,119,183,185 D@28:250,119,183,185 T@40:258,223 T@50:258,223 T@70:258,223
test `awk '/^F /{f=$2} f>=70&&f<112&&/^T 40 /{print $3}' $T/sim_fx_pay.log | sort -u | wc -l` = 20 || { echo "effects: the pay does not float up"; bad=1; }
is "a button under the stylus" "`awk -v k="\`pic mixspriteno_hover\`" '/^F /{f=$2} /^I /&&$2" "$3==k{print f}' $T/sim_fx_mix.log | tr '\n' ' '`" "30 120 170 "
# the break: CALiCOMP starts and is waited for, then it shuts down and the bar goes on
save "day=2\nclient=3\nstage=6\nphase=3\npointer=0\nfunds=100\n"
run break 820 A@600 A@760
is "sounds of the break" "`snd break 9 750`" "calicomp_startup calicomp_shutdown "
test -n "`at break 420 430 "\`pic bumper1 18\`"`" && test -z "`at break 570 590 "\`pic bumper1\`"`" && test "`at break 600 700 "\`pic bumper2\`"`" = "0.10 0.20 0.30 0.40 0.50 0.60 0.70 0.80 0.90 1.00 " && grep -q 'A bgm last_call' $T/sim_fx_break.log || { echo "effects: the break screen"; bad=1; }
run skip 140 A@30 A@84
is "a break that is skipped" "`snd skip 9 140`" "calicomp_startup calicomp_shutdown "
# at home: the opening of the song, then the song; the phone comes on; the home button; the sounds' volume
save "day=5\nclient=1\nstage=0\nphase=2\npointer=0\nfunds=100\n"
run home 1500 A@20 A@30 T@50:160,118 T@80:160,226
is "songs at home" "`awk '/^F /{f=$2} /^A track/&&f>8{n++; if(n==2)x=(f>1200&&f<1300)} END{print n, x}' $T/sim_fx_home.log`" "2 1"
is "the phone" "`snd home 25 100`" "boot_up cancel_sound "
# going to work: the bar opens with the greeting, never with the reminder of an order (its "Jill" is gold) for a moment
for d in 1 2 3 5 8 14; do
save "day=$d\nclient=1\nstage=0\nphase=2\npointer=0\nfunds=900\nowned=4096\n"; run work$d 60 B@24 T@30:285,60
is "going to work on day $d" "`grep -c '^T 8 175 [^ ]* ff5ad6ff' $T/sim_fx_work$d.log` `awk '/^F /{f=$2} /^T 8 175 0.42/{print f; exit}' $T/sim_fx_work$d.log`" "0 31"
done
# the save screen: the picture of the break behind it from the title, Jill's room behind it at home
save "day=5\nclient=1\nstage=0\nphase=2\npointer=0\nfunds=100\nowned=4096\n"
$H $D $T/sim_fx_back.log 60 START@1 RIGHT@3 A@5 A@12 A@20 X@30 > /dev/null
on() { awk -v n=$1 -v k="$2" '/^F /{f=$2} f==n&&/^S /{s=$2} f==n&&s==0&&/^I /&&$2" "$3==k{x=1} END{print x+0}' $T/sim_fx_back.log; }
b=`pic break_skin`; r=`awk '/^F /{f=$2} f==28&&/^S /{s=$2} f==28&&s==0&&/^I /{print $2" "$3; exit}' $T/sim_fx_back.log`
is "behind the save screen" "`on 9 "$b"``on 40 "$b"``on 40 "$r"``grep -c '^MISSING\|^HIDDEN' $T/sim_fx_back.log`" "1010"
# the launch: the black grid opens the first logo, changes it for the second, closes before the city and changes to the title after a tap
rm -f $V/*; $H $D $T/sim_fx_launch.log 560 A@460 > /dev/null
is "the mosaic at the launch" "`awk '/^F /{f=$2;s=-1} /^S /{s=$2} s==0&&/^R .* ff000000 0.99/&&f!=l{if(f!=l+1){if(l)printf "-%s ",l; printf "%s",f} l=f} END{print "-"l}' $T/sim_fx_launch.log`" "-35 185-255 405-439 460-530"
is "its squares" "`awk '/^F /{f=$2;s=-1} /^S /{s=$2} s==0&&/^R .* ff000000 0.99/&&f>=460&&f<=496{w=$4+0; if(f!=l&&w!=p){printf "%s ",w; p=w} l=f}' $T/sim_fx_launch.log`" "2 4 6 8 12 14 16 18 400 "
[ $bad = 0 ] && echo "effects: guests fade, the mixer flashes and tells, the break screen, the sounds of screens OK"
exit $bad
