# va11ds - build with devkitPro (devkitARM + libctru + citro2d + 3dstools).
#   export DEVKITPRO=/opt/devkitpro
#   python3 tools/pack.py --win data.win --scripts scripts --out build_data
#   make
ifeq ($(filter test%,$(MAKECMDGOALS)),)
ifeq ($(strip $(DEVKITPRO)),)
$(error Set DEVKITPRO, e.g. export DEVKITPRO=/opt/devkitpro)
endif
endif
DEVKITARM := $(DEVKITPRO)/devkitARM
CC        := $(DEVKITARM)/bin/arm-none-eabi-gcc
TOOLS     := $(DEVKITPRO)/tools/bin

TARGET := va11ds
DATA   := build_data
ARCH   := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -g -Wall -O2 -mword-relocations -ffunction-sections $(ARCH) -D__3DS__ -std=gnu11 \
          -I$(DEVKITPRO)/libctru/include -I$(DEVKITPRO)/portlibs/3ds/include -Isource
LDFLAGS := -specs=3dsx.specs -g $(ARCH) -L$(DEVKITPRO)/libctru/lib -L$(DEVKITPRO)/portlibs/3ds/lib
LIBS   := -lvorbisidec -logg -lcitro2d -lcitro3d -lctru -lm      # Tremor + libogg: pacman -S 3ds-libvorbisidec 3ds-libogg

OBJS   := $(patsubst source/%.c,build/%.o,$(wildcard source/*.c))
T3S    := $(wildcard $(DATA)/gfx/*.t3s)
T3X    := $(patsubst $(DATA)/gfx/%.t3s,romfs/gfx/%.t3x,$(T3S))

all: $(TARGET).3dsx

build/%.o: source/%.c
	@mkdir -p build
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
-include $(OBJS:.o=.d)      # a changed header rebuilds every part that uses it
$(OBJS): Makefile

$(TARGET).elf: $(OBJS)
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

# textures: every sheetN.t3s -> romfs/gfx/sheetN.t3x (tex3ds resolves png paths next to the .t3s)
romfs/gfx/%.t3x: $(DATA)/gfx/%.t3s
	@mkdir -p romfs/gfx
	cd $(DATA)/gfx && $(TOOLS)/tex3ds -i $(notdir $<) -o $(abspath $@)

romfs/.staged: $(DATA)/romfs/index.txt
	@mkdir -p romfs
	cp -r $(DATA)/romfs/. romfs/
	@mkdir -p romfs/music
	cp $(DATA)/sdmc/3ds/va11ds/audio/*.ogg romfs/music/
	@touch $@

$(TARGET).smdh:
	$(TOOLS)/smdhtool --create "VA-11 Hall-A" "VA-11 Hall-A (personal fan port)" "fan build" $(DEVKITPRO)/libctru/default_icon.png $@

$(TARGET).3dsx: $(TARGET).elf $(TARGET).smdh romfs/.staged $(T3X)
	$(TOOLS)/3dsxtool $(TARGET).elf $@ --smdh=$(TARGET).smdh --romfs=romfs

# Host-side tests (no devkitPro needed). Run after tools/pack.py.
#   make test                      unit tests + headless runs of the real main.c (dialogue, mixer, bar shift)
#   make test WIN=/path/data.win   additionally checks mixer and story tables against the game's own bytecode
WIN ?=
SAN := -fsanitize=address,undefined
# Tremor (libvorbisidec) for the host audio tests: on Ubuntu `apt install libvorbisidec-dev libogg-dev`, or pass TREMOR_FLAGS yourself
TREMOR_FLAGS ?= $(shell pkg-config --cflags --libs vorbisidec 2>/dev/null || echo -lvorbisidec -logg)
T ?= /tmp
PY ?= python3
PARTS ?= 1             # how many copies share the two tests that write many small files
MUSIC_TEST ?= 1        # 0 when TREMOR_FLAGS points at tests/stubs/silent, which cannot decode
test: test-units test-app test-drinks test-story
test-units:
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_script tests/test_script.c source/script.c
	$(T)/test_script $(wildcard $(DATA)/romfs/scripts/eng/*.txt)
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_core tests/test_core.c source/audio_core.c
	$(T)/test_core
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_mixer tests/test_mixer.c source/mixer.c
	$(T)/test_mixer
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_story tests/test_story.c source/script.c source/story.c
	$(T)/test_story $(DATA)/romfs
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_save tests/test_save.c source/save.c source/bar.c source/endings.c source/story.c source/mixer.c
	@pids=""; i=0; while [ $$i -lt $(PARTS) ]; do $(T)/test_save $(DATA)/romfs $$i $(PARTS) & pids="$$pids $$!"; i=$$((i+1)); done; for p in $$pids; do wait $$p || exit 1; done
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_playlist tests/test_playlist.c source/playlist.c
	@pids=""; i=0; while [ $$i -lt $(PARTS) ]; do $(T)/test_playlist $$i $(PARTS) & pids="$$pids $$!"; i=$$((i+1)); done; for p in $$pids; do wait $$p || exit 1; done
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_bar tests/test_bar.c source/bar.c source/endings.c source/story.c source/mixer.c source/script.c
	$(T)/test_bar $(DATA)/romfs
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_days tests/test_days.c source/bar.c source/endings.c source/story.c source/mixer.c source/script.c
	$(T)/test_days $(DATA)/romfs
	gcc -Wall -Wextra -O2 -Wno-stringop-truncation -o $(T)/test_who tests/test_who.c source/bar.c source/endings.c source/story.c source/mixer.c source/script.c source/sunday.c
	$(T)/test_who $(DATA)/romfs
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_anna tests/test_anna.c source/anna.c source/script.c
	$(T)/test_anna $(DATA)/romfs
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_sunday tests/test_sunday.c source/sunday.c source/script.c source/story.c source/bar.c source/endings.c source/mixer.c
	$(T)/test_sunday $(DATA)/romfs
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_endings tests/test_endings.c source/endings.c source/bar.c source/story.c source/mixer.c source/script.c
	$(T)/test_endings $(DATA)/romfs
ifeq ($(strip $(MUSIC_TEST)),1)
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_music tests/test_music.c source/music.c source/audio_core.c $(TREMOR_FLAGS) -lm
	ASAN_OPTIONS=detect_leaks=0 $(T)/test_music $(DATA)
else
	@echo "audio decoding test SKIPPED (no Tremor library on this PC)"
endif
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_shop tests/test_shop.c source/shop.c
	$(T)/test_shop $(DATA)/romfs
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_apps tests/test_apps.c source/apps.c source/save.c source/bar.c source/endings.c source/story.c source/mixer.c
	$(T)/test_apps $(DATA)/romfs $(T)/apps_saves
	gcc -Wall -Wextra -O2 $(SAN) -o $(T)/test_shmup tests/test_shmup.c source/shmup.c -lm
	$(T)/test_shmup $(DATA)/romfs
	gcc -Wall -Wextra -O2 $(SAN) -o $(T)/test_textlog tests/test_textlog.c source/textlog.c
	$(T)/test_textlog
	gcc -Wall -Wextra -O2 $(SAN) -o $(T)/test_trophy tests/test_trophy.c source/trophy.c
	$(T)/test_trophy $(T)/trophies.tmp
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_extras tests/test_extras.c source/extras.c
	$(T)/test_extras
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_book tests/test_book.c source/book.c
	$(T)/test_book
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_ngplus tests/test_ngplus.c source/bar.c source/endings.c source/story.c source/mixer.c source/script.c source/save.c
	$(T)/test_ngplus $(DATA)/romfs
ifneq ($(wildcard $(DATA)/romfs/ru/index.txt),)
	gcc -Wall -Wextra -O1 $(SAN) -o $(T)/test_lang tests/test_lang.c source/script.c
	@! grep -n '#' $(DATA)/romfs/home.txt $(DATA)/romfs/news.txt $(DATA)/romfs/ru/home.txt $(DATA)/romfs/ru/news.txt && echo "no line-break marks left in the talks at home OK"
	$(T)/test_lang $(DATA)/romfs/scripts/eng $(DATA)/romfs/scripts/rus $(patsubst $(DATA)/romfs/scripts/rus/%.txt,%,$(wildcard $(DATA)/romfs/scripts/rus/*.txt $(DATA)/romfs/scripts/rus/1.2/*.txt))
endif
test-app:
	gcc -Wall -Wextra -O1 -g $(SAN) -Itests/stubs -Isource -o $(T)/host_sim tests/host_sim.c $(TREMOR_FLAGS) -lm
	$(T)/host_sim $(DATA) $(T)/sim.log 300 START@1 SELECT@2 A@20 A@40 SELECT@100 RIGHT@110 RIGHT@120 SELECT@130 D@140:100,119,183,185 D@150:250,119,183,185 T@160:250,223 T@200:250,223 T@230:250,223
	$(T)/host_sim $(DATA) $(T)/sim_bar.log 700 START@1 SELECT@2 SELECT@5 SELECT@6 SELECT@7 $(foreach f,$(shell seq 20 2 360),A@$(f)) D@397:100,119,183,185 D@401:100,119,183,185 D@404:250,119,183,185 T@407:250,223 T@470:250,223 $(foreach f,$(shell seq 520 2 600),A@$(f))
	$(T)/host_sim $(DATA) $(T)/sim_juke.log 200 START@1 SELECT@2 SELECT@5 SELECT@6 SELECT@7 SELECT@8 T@20:200,220 T@30:80,20 T@40:180,20 T@44:180,54 T@48:200,220 B@100 B@110 RIGHT@120 Y@150
	@cp $(DATA)/sdmc/3ds/va11ds/playlist.txt $(T)/sim_playlist.txt
	$(T)/host_sim $(DATA) $(T)/sim_title.log 200 START@1 RIGHT@3 RIGHT@5 A@8 LEFT@10 B@12 LEFT@13 LEFT@14 A@16 A@44 A@60 Y@66 $(foreach f,$(shell seq 70 4 126),A@$(f))
	@grep -q "Music (BGM)" $(T)/sim_title.log && grep -q "title[0-9] [0-9]* 0.0 0.0" $(T)/sim_title.log && grep -q "scene0 0 35.0 2.0" $(T)/sim_title.log && echo "title -> settings -> new game -> intro -> bar shift run OK"
ifneq ($(wildcard $(DATA)/romfs/ru/index.txt),)
	@# Settings: down twice to the language, right = Russian, left = English again, a tap = Russian; it is kept for the next start
	@rm -rf $(T)/langsim; mkdir -p $(T)/langsim/gfx $(T)/langsim/sdmc/3ds/va11ds/save; cp -r $(DATA)/romfs $(T)/langsim/; cp $(DATA)/gfx/*.t3s $(T)/langsim/gfx/
	VA11_KEEP_SAVES=1 $(T)/host_sim $(T)/langsim $(T)/sim_lang.log 130 START@1 RIGHT@3 RIGHT@5 A@8 DOWN@20 DOWN@22 RIGHT@30 LEFT@50 T@70:210,165 T@90:160,215
	@S=`awk -F'\t' '$$1=="titlesettings"{print $$2}' $(DATA)/romfs/ru/strings.txt`; at() { awk -v F=$$1 '$$1=="F"{on=($$2==F)} on' $(T)/sim_lang.log | grep -c "$$2"; }; \
	test `at 28 "$$S"` = 0 && test `at 40 "$$S"` -gt 1 && test `at 40 '^I font0r '` -gt 9 && test `at 60 "$$S"` = 0 && test `at 60 '^I font0r '` = 0 && test `at 120 "$$S"` -gt 1 && grep -q '^10 10 0 0 1$$' $(T)/langsim/sdmc/3ds/va11ds/save/settings.txt
	VA11_KEEP_SAVES=1 $(T)/host_sim $(T)/langsim $(T)/sim_lang2.log 700 START@1 RIGHT@3 RIGHT@5 A@8 B@12 LEFT@14 LEFT@16 A@20 A@50 A@70 A@90 $(foreach f,$(shell seq 100 6 690),A@$(f))
	@grep -q '^I font0r ' $(T)/sim_lang2.log && ! grep -q '^I font0 ' $(T)/sim_lang2.log && ! grep -h '^MISSING\|^HIDDEN\|NOWORD' $(T)/sim_lang.log $(T)/sim_lang2.log && echo "settings: English <-> Russian, kept for the next start OK"
endif
	$(T)/host_sim $(DATA) $(T)/sim_plus_a.log 40 START@1 X@5 DOWN@8 A@10
	@grep -q "anna0 0" $(T)/sim_plus_a.log && echo "title + button: Anna opens her chapter (keys) OK"
	$(T)/host_sim $(DATA) $(T)/sim_plus_e.log 40 START@1 UP@5 A@8 DOWN@11 A@14
	@grep -q "anna0 0" $(T)/sim_plus_e.log && echo "title + button: the D-pad alone reaches it and Anna's chapter OK"
	$(T)/host_sim $(DATA) $(T)/sim_plus_f.log 40 START@1 RIGHT@3 UP@5 LEFT@7 DOWN@9 DOWN@11 A@14
	$(T)/host_sim $(DATA) $(T)/sim_plus_g.log 40 START@1 RIGHT@3 UP@5 A@8
	@grep -q "^T .*Language" $(T)/sim_plus_f.log && ! grep -q "^T .*Language" $(T)/sim_plus_g.log && grep -q "^T .*Trophies: " $(T)/sim_plus_g.log && echo "title: the D-pad walks to the trophies, the + and the settings OK"
	$(T)/host_sim $(DATA) $(T)/sim_plus_b.log 40 START@1 T@5:20,15 T@10:200,18
	@grep -q "anna0 0" $(T)/sim_plus_b.log && echo "title + button: Anna opens her chapter (touch) OK"
	$(T)/host_sim $(DATA) $(T)/sim_plus_c.log 40 START@1 T@5:20,15 T@10:100,18 T@12:60,60
	@grep -q "day -2  client 1  stage 1" $(T)/sim_plus_c.log && echo "title + button: Prologue opens its first chapter OK"
	$(T)/host_sim $(DATA) $(T)/sim_plus_d.log 40 START@1 X@5 B@8 A@10
	@grep -q "title0 6 99.0 104.0" $(T)/sim_plus_d.log && ! grep -q "anna0 0" $(T)/sim_plus_d.log && echo "title + button: B closes it without starting anything OK"
	$(T)/host_sim $(DATA) $(T)/sim_boot.log 200 A@20 A@45 A@130
	@a=`awk '$$1=="F"{on=($$2==10)} on && $$1=="I" && $$2 ~ /^boot/' $(T)/sim_boot.log | wc -l`; b=`awk '$$1=="F"{on=($$2==110)} on && $$1=="T" && /Click to start/' $(T)/sim_boot.log | wc -l`; c=`awk '$$1=="F"{on=($$2==150)} on && $$1=="T" && /New Game/' $(T)/sim_boot.log | wc -l`; test $$a -gt 0 && test $$b -gt 0 && test $$c -gt 0 && echo "logo at launch, tap skips to 'click to start', then the menu OK"
	$(T)/host_sim $(DATA) $(T)/sim_quit.log 200 START@1 T@10:250,200
	@test `grep -c "^F " $(T)/sim_quit.log` -lt 20 && echo "Quit from the title screen OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=2\nclient=1\nstage=15\nphase=1\npointer=0\ndrunk=-1\ntips=40\nearned=500\nfunds=100\nserved=3\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_save.log 140 START@1 RIGHT@3 A@5 A@8 D@12:100,119,183,185 D@15:100,119,183,185 D@18:250,119,183,185 T@24:250,223 T@40:250,223 A@70 X@75 A@77 DOWN@79 A@81 A@85 START@95 A@103 DOWN@105 A@107 A@111
	@grep -q "^funds=1090$$" $(DATA)/sdmc/3ds/va11ds/save/slot02.sav && grep -q "^day=3$$" $(DATA)/sdmc/3ds/va11ds/save/slot02.sav && awk '$$1=="F"{on=($$2==135)} on && $$1=="T"' $(T)/sim_save.log | grep -q "Funds: \$$1090" && echo "save at the end of a shift -> title -> load lands at home on the next day OK"
	$(T)/host_sim $(DATA) $(T)/sim_nosave.log 120 START@1 A@5 A@32 A@48 Y@50 A@60 X@80 SELECT@90
	@! grep -q "LIFE BACKUP\|Save or load your game\|JUKEBOX" $(T)/sim_nosave.log && echo "no saving or music picking in the middle of a shift OK"
	$(T)/host_sim $(DATA) $(T)/sim_phone.log 100 START@1 A@5 A@32 A@48 T@52:157,166 T@60:160,118 T@66:160,106 T@70:148,203 T@74:160,93 T@78:160,60
	@test -f $(DATA)/sdmc/3ds/va11ds/save/slot10.sav && echo "phone UI by touch (SAVE, page tab 3, second row -> slot 10) OK"
	$(T)/host_sim $(DATA) $(T)/sim_phone_back.log 100 START@1 A@5 A@32 A@48 T@52:157,166 T@60:160,118 T@66:160,106 T@70:100,226 T@74:100,226
	@awk '$$1=="F"{on=($$2==68)} on && $$1=="T"' $(T)/sim_phone_back.log | grep -q "Choose a slot" && awk '$$1=="F"{on=($$2==90)} on && $$1=="T"' $(T)/sim_phone_back.log | grep -q "Jill" && echo "phone back button (list -> home -> closes) OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=3\nclient=0\nstage=1\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=1234\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_hubload.log 40 START@1 RIGHT@3 A@5 A@8 A@14
	@grep -q "Funds: \$$1234" $(T)/sim_hubload.log && grep -q "THU 15/12" $(T)/sim_hubload.log && echo "loading a hub save lands in the apartment with its funds and date OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=2\nclient=1\nstage=15\nphase=1\npointer=0\ndrunk=-1\ntips=40\nearned=500\nfunds=100\nserved=3\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_payday.log 120 START@1 RIGHT@3 A@5 A@8 D@12:100,119,183,185 D@15:100,119,183,185 D@18:250,119,183,185 T@24:250,223 T@40:250,223 A@70 A@80 A@90 A@100
	@grep -q "RESULTS" $(T)/sim_payday.log && grep -q "Total funds: \$$1090" $(T)/sim_payday.log && grep -q "Funds: \$$1090" $(T)/sim_payday.log && grep -q "THU 15/12" $(T)/sim_payday.log && echo "end of shift pays earnings and tips into funds and moves to the next day's apartment OK"
	$(T)/host_sim $(DATA) $(T)/sim_hubphone.log 120 START@1 A@5 A@32 A@48 T@52:157,166 T@60:160,118 A@70
	@grep -q "Save or load your game" $(T)/sim_hubphone.log && echo "hub: padlock unlocks the phone, the Life Backup tile opens the save screen OK"
	$(T)/host_sim $(DATA) $(T)/sim_home.log 90 START@1 A@5 A@32 $(foreach f,$(shell seq 37 4 73),A@$(f))
	@grep -q "who was that letter from" $(T)/sim_home.log && ! grep -q "Tap the padlock" $(T)/sim_home.log && echo "apartment shows the day's Jill / Fore lines OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=3\nclient=0\nstage=1\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=1100\nserved=0\nstage_set=0\nvolume=256\nctx.ngplus_flag=1\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_shop.log 80 START@1 RIGHT@3 A@5 A@8 T@10:5,5 T@12:280,90 T@16:160,19 T@18:160,19 T@20:160,19 T@22:230,221 T@25:230,221 T@28:160,19 T@31:160,19 T@33:160,19 T@40:285,222 X@46 A@50 A@54
	@grep -q "about to buy the Cute Clay Houses for" $(T)/sim_shop.log && grep -q "SOLD!" $(T)/sim_shop.log && grep -q "Bought: Cute Clay Houses" $(T)/sim_shop.log && grep -q "Funds: \$$100\b" $(T)/sim_shop.log && grep -q "^owned=1048577$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^funds=100$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && echo "shop: buy a decoration and a song by touch, money comes off, ownership is saved OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=3\nclient=0\nstage=1\nphase=2\nfunds=1100\npointer=0\ndrunk=-1\ntips=0\nearned=0\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_shop2.log 60 START@1 RIGHT@3 A@5 A@8 T@10:5,5 T@12:280,90 T@20:230,221 T@25:230,221 R@30 R@35
	@grep -q "1/2" $(T)/sim_shop2.log && grep -q "2/2" $(T)/sim_shop2.log && ! grep -q "3/\|Hopes And Dreams" $(T)/sim_shop2.log && echo "shop: a first game has two pages OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=12\nclient=1\nstage=0\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=9000\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_apps.log 400 START@1 RIGHT@3 A@5 A@8 A@20 A@24 T@30:100,30 A@40 DDOWN@50 B@60 B@64 T@70:190,160 T@80:150,170 B@90 B@94 T@100:120,160 T@110:150,20 T@120:150,50 T@126:150,50 T@140:240,10 T@146:150,90 T@152:150,90 B@160 T@166:90,170 B@172 T@178:90,195 B@184 B@188 X@200 A@210 A@220 A@230 > /dev/null
	@awk '/^F/{f=$$2} f==36&&/^I dubase 0/{a=1} f==48&&/^I du18 0/{b=1} f==75&&/^I mkbase 0/{c=1} f==85&&/^I mk3 0/{d=1} f==105&&/^I nc0 0/{e=1} f==122&&/^I wall0 0/{g=1} f==130&&/^I wall1 0/{h=1} f==170&&/^I nc6 0/{i=1} f==181&&/^I nc7 0/{j=1} /^MISSING|^HIDDEN/{x=1} END{exit !(a&&b&&c&&d&&e&&g&&h&&i&&j&&!x)}' $(T)/sim_apps.log
	@grep -q "Funds: \$$500" $(T)/sim_apps.log && grep -q "^wall=1$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^table=2$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^camo=262146$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && echo "phone: forum, blog and Nanocamo open; a wallpaper and a table cover are bought, seen in the room and saved OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=5\nclient=1\nstage=0\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=500\nowned=1040\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_crt.log 1300 START@1 RIGHT@3 A@5 A@8 A@20 SELECT@40 A@50 START@90 A@125-700 UP@150-156 START@200 START@230 BOSS@300 X@1110 A@1120 A@1130 A@1140 B@1150 B@1155 Y@1170 T@1200:30,30 > /dev/null
	@k=`awk '$$2=="mixlogo"&&$$3==1{print $$4" "$$5}' $(DATA)/romfs/index.txt`; awk -v k="$$k" '/^F/{f=$$2} f==45&&/Play Model Warrior/{a=1} f==88&&/PRESS A BUTTON/{b=1} f==210&&/PAUSE/{c=1} f==210&&/^R 0.0 0.0 400.0 240.0/&&$$7>0.8{x=1} f==880&&/JUSTICE/{d=1} /^A bgm stage_theme/{e=1} f>1108&&/^A bgm safe_haven_loop/{x=1} f>1108&&/^I jul0/{x=1} $$1=="I"&&$$2" "$$3==k{if(f<1200)x=1; else g=1} /^MISSING|^HIDDEN/{x=1} END{exit !(a&&b&&c&&d&&e&&g&&!x)}' $(T)/sim_crt.log
	@grep -q "^ctx.shooterdone=1$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && echo "console: the question, the title, pause, the boss beaten, home again; the win is saved and gives the recipe book its other look OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=5\nclient=1\nstage=0\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=500\nowned=1024\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_crt2.log 120 START@1 RIGHT@3 A@5 A@8 A@20 SELECT@40 T@50:20,20 A@60 > /dev/null; ! grep -q 'Console\|Model Warrior\|^I jul0' $(T)/sim_crt2.log && echo "console: no cartridges, no game OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=13\nclient=1\nstage=0\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=500\nowned=1040\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_crt2.log 120 START@1 RIGHT@3 A@5 A@8 A@20 SELECT@40 T@50:20,20 A@60 > /dev/null; ! grep -q 'Console\|Model Warrior\|^I jul0' $(T)/sim_crt2.log && echo "console: no electricity, no game OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=1\nclient=1\nstage=0\nphase=0\nscript=script1\npointer=1\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_log.log 1460 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 2 120),A@$(f)) UP@140 DOWN@170 $(foreach f,$(shell seq 190 2 500),A@$(f)) Y@520 $(foreach f,$(shell seq 530 2 1100),A@$(f)) SELECT@1150 UP@1180-1260 B@1330 SELECT@1400 T@1440:160,100 > /dev/null
	@awk '/^F/{f=$$2} /^A sfx log/{h=h" "$$3"@"f} /^T 26 /&&/ 330 /&&$$3==162{t[f]=$$0} /^R 368.0/{b[f]=$$3} /^MISSING|^HIDDEN/{x=1} END{exit !(h==" logshow@140 loghide@170 logshow@1150 loghide@1330 logshow@1400 loghide@1440"&&t[1175]!=""&&t[1175]==t[1430]&&t[1300]!=""&&t[1300]!=t[1175]&&b[1175]>b[1300]&&t[1390]==""&&!x)}' $(T)/sim_log.log && echo "past lines: opens over a scene and at the mixer, scrolls, closes three ways OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/settings.txt $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=19\nclient=1\nstage=8\nphase=0\nscript=script19\npointer=9\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nbills=7\nserved=0\nstage_set=0\nvolume=256\nctx.sei5=good\nctx.sei6=good\nctx.stel1=right\nctx.stel2=right\nctx.stel4=right\nctx.stel5=right\nctx.miki1=tea\nctx.alma7=btini\nctx.dorodrink1=pwman\nctx.dorodrink7=woman\nctx.miki5=tea\nctx.truevirgilio2=right\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_log2.log 10070 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 4 60),A@$(f)) A@200 $(foreach f,$(shell seq 9520 20 10000),A@$(f)) SELECT@10020 > /dev/null; awk '/^F/{f=$$2} f==10050&&/^T 26 /&&/ 330 /{n++} END{exit n!=3}' $(T)/sim_log2.log && echo "past lines: also in the endings OK"
	@sh tests/trophies.sh $(T)/host_sim $(DATA) $(T)
	@sh tests/effects.sh $(T)/host_sim $(DATA) $(T)
	@sh tests/saves.sh $(T)/host_sim $(DATA) $(T)
	@sh tests/wipes.sh $(T)/host_sim $(DATA) $(T) $(PY)
	@sh tests/players.sh $(T)/host_sim $(DATA) $(T) $(PY)
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=1\nclient=1\nstage=0\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_day1.log 80 START@1 RIGHT@3 A@5 A@8 A@20 A@24 T@30:100,30 T@34:280,90 T@40:100,160 T@44:200,160 > /dev/null
	@awk '/^F/{f=$$2} f>28&&/^I (du|mk|nc)/{x=1} f==70&&/^T .*Go to/{a=1} f==70&&/^T .* Shop$$/{x=1} END{exit !(a&&!x)}' $(T)/sim_day1.log && echo "phone: on day 1 the shop and the later apps are still closed OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=0\nclient=1\nstage=0\nphase=2\nfunds=1100\nowned=1\nwall=9\ntable=1\ncamo=131584\ncareer=777\nctx.ngplus_flag=1\npointer=0\ndrunk=-1\ntips=0\nearned=0\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_ngplus.log 400 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 40 4 244),A@$(f)) T@340:5,5 X@376 A@380 A@384 > /dev/null
	@grep -q "GAME START!" $(T)/sim_ngplus.log && grep -q "tequila-seasoned" $(T)/sim_ngplus.log && grep -q "Chapter 1: Primera" $(T)/sim_ngplus.log && grep -q "A bgm dusk" $(T)/sim_ngplus.log && grep -q "^day=1$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^funds=1100$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^owned=1$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^wall=9$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^camo=131584$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^career=777$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^ctx.ngplus_flag=1$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && ! grep -q "RESULTS" $(T)/sim_ngplus.log && ! grep -q "^MISSING" $(T)/sim_ngplus.log && echo "NG+ save: Anna's opening, day one, money, items and wallpaper kept OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=2\nclient=1\nstage=0\nphase=2\nfunds=1100\nowned=1\ncareer=777\nctx.ngplus_flag=1\npointer=0\ndrunk=-1\ntips=0\nearned=0\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_ngshop.log 80 START@1 RIGHT@3 A@5 A@8 T@20:5,5 T@25:280,90 T@32:230,221 T@36:230,221 T@40:160,19 T@43:160,19 T@46:160,19 T@50:285,222 X@56 A@60 A@64 > /dev/null
	@grep -q "3/3" $(T)/sim_ngshop.log && grep -q "Bought: Hopes And Dreams" $(T)/sim_ngshop.log && grep -q "^funds=600$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && grep -q "^owned=1048577$$" $(DATA)/sdmc/3ds/va11ds/save/slot01.sav && ! grep -q "^MISSING" $(T)/sim_ngshop.log && echo "NG+: the shop has its third page OK"
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=6\nclient=1\nstage=1\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nctx.stel1=right\nctx.stel2=right\nctx.ngplus_flag=1\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_day6.log 4600 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 20 2 2000),A@$(f)) $(foreach f,$(shell seq 700 120 2000),Y@$(f)) $(foreach f,$(shell seq 2002 4 4500),A@$(f)) > /dev/null
	@grep -q "BREAK" $(T)/sim_day6.log && grep -q "Beers so far: [1-9]" $(T)/sim_day6.log && grep -q "A bgm friendly_conversation_loop" $(T)/sim_day6.log && grep -q "A bgm youve_got_me" $(T)/sim_day6.log && grep -q "A bgm transition_1" $(T)/sim_day6.log && grep -q "Chapter 2: Amarga" $(T)/sim_day6.log && grep -q "$$(sed -n 's/^date7\t//p' $(DATA)/romfs/strings.txt)" $(T)/sim_day6.log && ! grep -q "RESULTS" $(T)/sim_day6.log && ! grep -q "^MISSING" $(T)/sim_day6.log && echo "day 6: break screen, bar, call with Dana, beers on the balcony, chapter 2 card, day 7 at home OK"
	@n=`awk '$$1=="spr" && $$2=="codec_chewedletter_spr"{print $$5}' $(DATA)/romfs/index.txt`; o=`awk '$$1=="spr" && $$2=="codec_letter_spr"{print $$5}' $(DATA)/romfs/index.txt`; grep -q "^I sun0 $$n " $(T)/sim_day6.log && ! grep -q "^I sun0 $$o " $(T)/sim_day6.log && echo "NG+: the letter was chewed on OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=13\nclient=1\nstage=1\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nctx.stel1=right\nctx.stel2=right\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_day13.log 3600 START@1 RIGHT@3 A@5 A@8 A@14 Y@20 $(foreach f,$(shell seq 40 2 3500),A@$(f)) > /dev/null
	@grep -q " picked " $(T)/sim_day13.log && grep -q "who chose Dare" $(T)/sim_day13.log && grep -q "Click on the portrait" $(T)/sim_day13.log && grep -q "Chapter 3: Dulce" $(T)/sim_day13.log && grep -q "A bgm transition_2" $(T)/sim_day13.log && grep -q "$$(sed -n 's/^date14\t//p' $(DATA)/romfs/strings.txt)" $(T)/sim_day13.log && ! grep -q "RESULTS" $(T)/sim_day13.log && ! grep -q "^MISSING" $(T)/sim_day13.log && echo "day 13: bar, truth or dare with three picks, call with Alma, chapter 3 card, day 14 at home OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/settings.txt $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=19\nclient=1\nstage=8\nphase=0\nscript=script19\npointer=9\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nbills=7\nserved=0\nstage_set=0\nvolume=256\nctx.sei5=good\nctx.sei6=good\nctx.stel1=right\nctx.stel2=right\nctx.stel4=right\nctx.stel5=right\nctx.miki1=tea\nctx.alma7=btini\nctx.dorodrink1=pwman\nctx.dorodrink7=woman\nctx.miki5=tea\nctx.truevirgilio2=right\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_endings.log 11865 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 4 60),A@$(f)) A@200 $(foreach f,$(shell seq 9520 20 11120),A@$(f)) $(foreach f,$(shell seq 11123 3 11856),A@$(f)) > /dev/null
	@grep -q "A bgm believe_in_me_who_believes_in_you" $(T)/sim_endings.log && grep -q "Did you have fun" $(T)/sim_endings.log && grep -q "Friday" $(T)/sim_endings.log && grep -q "Sunday" $(T)/sim_endings.log && ! grep -q "Wednesday" $(T)/sim_endings.log && test `grep -c "A bgm until_we_meet_again" $(T)/sim_endings.log` = 4 && grep -q "A bgm your_love_is_a_drug" $(T)/sim_endings.log && test "`grep 'A bgm' $(T)/sim_endings.log | tail -1`" = "A bgm dusk" && test "`grep 'A bgm' $(T)/sim_endings.log | tail -2 | head -1`" = "A bgm another_satisfied_customer_loop" && grep -q "Thank you for playing!" $(T)/sim_endings.log && grep -q "day 0  client 1  stage 0" $(T)/sim_endings.log && ! grep -q "RESULTS" $(T)/sim_endings.log && ! grep -q "^MISSING" $(T)/sim_endings.log && echo "after day 19: credits, the talk, all five good endings, New Game Plus OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=19\nclient=1\nstage=8\nphase=0\nscript=script19\npointer=9\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nbills=3\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_badend.log 10710 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 4 60),A@$(f)) A@200 $(foreach f,$(shell seq 9520 20 10680),A@$(f)) DOWN@10685 A@10688 A@10691 DOWN@10693 A@10696 > /dev/null
	@grep -q "Wednesday" $(T)/sim_badend.log && ! grep -q "Sunday" $(T)/sim_badend.log && test "`grep 'A bgm' $(T)/sim_badend.log | tail -1`" = "A bgm another_satisfied_customer_loop" && grep -q "^day=0$$" $(DATA)/sdmc/3ds/va11ds/save/slot02.sav && grep -q "^phase=2$$" $(DATA)/sdmc/3ds/va11ds/save/slot02.sav && grep -q "^funds=100$$" $(DATA)/sdmc/3ds/va11ds/save/slot02.sav && grep -q "^bills=0$$" $(DATA)/sdmc/3ds/va11ds/save/slot02.sav && test "`grep '^ctx' $(DATA)/sdmc/3ds/va11ds/save/slot02.sav | grep -v distracted`" = "ctx.ngplus_flag=1" && ! grep -q "^MISSING" $(T)/sim_badend.log && echo "rent not paid: only the other ending, then the NG+ save OK"
	VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_ngtitle.log 20 START@1
	@n=`awk '$$1=="spr" && $$2=="jilltitle_ngplus_spr" && $$3==0{print $$4" "$$5}' $(DATA)/romfs/index.txt`; grep -q "^I $$n " $(T)/sim_ngtitle.log && ! grep -q "^I title0 2 " $(T)/sim_ngtitle.log && rm -f $(DATA)/sdmc/3ds/va11ds/save/settings.txt && echo "the title picture changes once the game was finished OK"
	@$(PY) tests/fired_case.py $(DATA)/romfs $(DATA)/sdmc/3ds/va11ds/save > $(T)/fired.txt; VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_gameover.log 260 START@1 `cat $(T)/fired.txt` > /dev/null
	@grep -q "A bgm better_luck_next_time" $(T)/sim_gameover.log && grep -q "end0" $(T)/sim_gameover.log && test "`grep 'A bgm' $(T)/sim_gameover.log | tail -1`" = "A bgm hopes_and_dreams_city_ed" && ! grep "^MISSING" $(T)/sim_gameover.log | grep -qv book0 && echo "third wrong easy drink: sent home, game over screen, the title OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=8\nclient=3\nstage=1\nphase=0\nscript=script8\npointer=20\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_call8.log 700 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 40 4 690),A@$(f)) > /dev/null
	@grep -q "A bgm where_do_i_go_from_here" $(T)/sim_call8.log && awk '/A bgm where_do_i_go_from_here/{c=1} c && /sun0/{s=1} s && /scene0/{print; exit}' $(T)/sim_call8.log | grep -q . && ! grep "^MISSING" $(T)/sim_call8.log | grep -qv book0 && echo "day 8: the call, then back to the bar OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=9\nclient=5\nstage=1\nphase=0\nscript=script9\npointer=46\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_call9.log 700 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 40 4 690),A@$(f)) > /dev/null
	@grep -q "A bgm where_do_i_go_from_here" $(T)/sim_call9.log && awk '/A bgm where_do_i_go_from_here/{c=1} c && /sun0/{s=1} s && /RESULTS/{print; exit}' $(T)/sim_call9.log | grep -q . && ! grep "^MISSING" $(T)/sim_call9.log | grep -qv book0 && echo "day 9: the call, then the results OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=12\nclient=3\nstage=1\nphase=0\nscript=script12\npointer=31\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_call12.log 700 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 40 4 690),A@$(f)) > /dev/null
	@grep -q "A bgm friendly_conversation_loop" $(T)/sim_call12.log && awk '/A bgm friendly_conversation_loop/{c=1} c && /sun0/{s=1} s && /scene0/{print; exit}' $(T)/sim_call12.log | grep -q . && ! grep "^MISSING" $(T)/sim_call12.log | grep -qv book0 && echo "day 12: the call, then back to the bar OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=18\nclient=3\nstage=1\nphase=0\nscript=script18\npointer=34\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_call18.log 700 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 40 4 690),A@$(f)) > /dev/null
	@grep -q "A bgm friendly_conversation_loop" $(T)/sim_call18.log && awk '/A bgm friendly_conversation_loop/{c=1} c && /sun0/{s=1} s && /scene0/{print; exit}' $(T)/sim_call18.log | grep -q . && ! grep "^MISSING" $(T)/sim_call18.log | grep -qv book0 && echo "day 18: the call, then back to the bar OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=4\nclient=1\nstage=1\nphase=0\nscript=script4\npointer=1\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_cue4.log 310 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 4 260),A@$(f)) T@300:200,220 > /dev/null
	@test "`grep '^A bgm\|^A track 0' $(T)/sim_cue4.log | cut -d' ' -f3- | tail -n +2 | tr '\n' ' '`" = "last_call - 0 welcome_to_valhalla " && test `grep -c 'A sfx shot' $(T)/sim_cue4.log` = 5 && echo "day 4: the bar's song, five shots, then the jukebox OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=18\nclient=1\nstage=2\nphase=0\nscript=script18\npointer=2\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_cue18.log 300 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 4 290),A@$(f)) > /dev/null
	@test "`grep '^A bgm\|^A track 0' $(T)/sim_cue18.log | cut -d' ' -f3- | tail -n +2 | tr '\n' ' '`" = "last_call (over it) go_go_streaming_chan - " && echo "day 18: Streaming-chan's own song OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=19\nclient=1\nstage=1\nphase=0\nscript=script19\npointer=1\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_cue19.log 1800 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 4 1790),A@$(f)) > /dev/null
	@test "`grep '^A bgm\|^A track 0' $(T)/sim_cue19.log | cut -d' ' -f3- | tail -n +2 | tr '\n' ' '`" = "last_call - where_do_i_go_from_here reminescence " && grep -q 'A sfx pageturn' $(T)/sim_cue19.log && echo "day 19: silence, then the last day's songs OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; $(T)/host_sim $(DATA) $(T)/sim_cueanna.log 1640 START@1 X@5 DOWN@8 A@10 $(foreach f,$(shell seq 30 4 1630),A@$(f)) > /dev/null
	@test "`grep '^A bgm\|^A track 0' $(T)/sim_cueanna.log | cut -d' ' -f3- | tail -n +2 | tr '\n' ' ' | cut -d' ' -f1-3`" = "- truth hopes_and_dreams_city_ed" && grep -q 'A sfx door2' $(T)/sim_cueanna.log && echo "Anna's chapter: her song, the door, the title OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=11\nclient=1\nstage=2\nphase=0\nscript=script11\npointer=42\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_pichack.log 640 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 6 498),A@$(f)) > /dev/null
	@test "`grep -c '^I hack0 ' $(T)/sim_pichack.log`" -ge 60 && ! grep -q '^HIDDEN\|^MISSING' $(T)/sim_pichack.log && echo "day 11: Alma's hack plays on both screens OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=11\nclient=1\nstage=2\nphase=0\nscript=script11\npointer=31\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_picalma.log 800 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 6 612),A@$(f)) > /dev/null
	@grep -q '^I pic0 2 .* 1.00$$' $(T)/sim_picalma.log && ! grep -q '^HIDDEN\|^MISSING' $(T)/sim_picalma.log && echo "day 11: Alma's picture OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=1\nclient=1\nstage=2\nphase=0\nscript=script1\npointer=58\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_picmask.log 200 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 6 90),A@$(f)) > /dev/null
	@awk '/^I scene/{print $$2,$$3}' $(T)/sim_picmask.log > $(T)/picmask.txt; m=`grep '^spr sei_mask_spr 7 ' $(DATA)/romfs/index.txt | cut -d' ' -f4,5`; b=`grep '^spr sei_spr 0 ' $(DATA)/romfs/index.txt | cut -d' ' -f4,5`; awk -v m="$$m" -v b="$$b" '$$0==m{a=1} $$0==b{if(!a)exit 1; s=1} END{exit !(a&&s)}' $(T)/picmask.txt && echo "day 1: Sei takes her helmet off OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; mkdir -p $(DATA)/sdmc/3ds/va11ds/save; echo 511 > $(DATA)/sdmc/3ds/va11ds/save/anna.txt; VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_picanna.log 2400 START@1 X@5 DOWN@8 A@10 $(foreach f,$(shell seq 30 4 1922),A@$(f)) A@2030 A@2200 A@2300 > /dev/null
	@grep -q '^I anna0 1 .* 1.00' $(T)/sim_picanna.log && grep -q 'It can change as you learn' $(T)/sim_picanna.log && ! grep -q '^HIDDEN\|^MISSING' $(T)/sim_picanna.log && echo "Anna's chapter: the last picture OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=18\nclient=1\nstage=2\nphase=0\nscript=script18\npointer=54\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nactor=sprite_stream|185|\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_chat.log 700 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 12 690),A@$(f)) > /dev/null
	@k=`awk '$$2=="stream_daki"{print $$4" "$$5}' $(DATA)/romfs/index.txt`; grep -q "^I $$k " $(T)/sim_chat.log && test `grep -c '^I chat0 ' $(T)/sim_chat.log` -gt 200 && echo "day 18: the viewers' chat and the pillow OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=19\nclient=1\nstage=8\nphase=0\nscript=script19\npointer=9\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_fade.log 1100 START@1 RIGHT@3 A@5 A@8 $(foreach f,$(shell seq 30 6 76),A@$(f)) > /dev/null
	@awk '$$1=="F"{f=$$2} /^I cred0 /{exit !(f>1000 && f<1060)}' $(T)/sim_fade.log && grep -q '^I cred0 ' $(T)/sim_fade.log && echo "day 19: the picture turns white before the credits OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf 'VA11DS-SAVE 1\nwhen=1700000000\nday=1\nclient=1\nstage=1\nphase=0\nscript=script1\npointer=1\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nserved=0\nstage_set=0\nvolume=256\nend\n' > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav
	@VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_plate.log 60 START@1 RIGHT@3 A@5 A@8 T@20:200,30 START@50 > /dev/null
	@k=`awk '$$2=="easter_egg_1"{print $$4" "$$5}' $(DATA)/romfs/index.txt`; awk -v k="$$k" '$$1=="F"{f=$$2} $$1=="I" && $$2" "$$3==k{if(f<20)a=1; if(f>21)b=1} END{exit !(a&&!b)}' $(T)/sim_plate.log && echo "tapping the title plate changes the panel OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*; $(T)/host_sim $(DATA) $(T)/sim_opening.log 60 START@1 X@5 DOWN@7 DOWN@9 A@11 > /dev/null; grep -q 'day 0  client 1  stage 0' $(T)/sim_opening.log && grep -q '^T .* Anna:' $(T)/sim_opening.log && echo "title + button: the opening with Anna OK"
	@$(T)/host_sim $(DATA) $(T)/sim_welcome.log 80 START@1 A@5 A@10 A@50 > /dev/null; grep -q 'We hope you have a good time!' $(T)/sim_welcome.log && awk '$$1=="F"{f=$$2} /Chapter 1: Primera/{exit !(f>=50)}' $(T)/sim_welcome.log && echo "New Game: a word of welcome, then day one OK"
	@$(T)/host_sim $(DATA) $(T)/sim_intro.log 5300 > /dev/null; for w in 'Glitch City' 'brutality' 'BTC-certified' 'here where this story'; do grep -q "$$w" $(T)/sim_intro.log || exit 1; done; grep -q 'A bgm hopes_and_dreams_city_ed' $(T)/sim_intro.log && echo "the opening plays by itself to the title OK"
	@rm -f $(DATA)/sdmc/3ds/va11ds/save/*
	$(T)/host_sim $(DATA) $(T)/sim_load_empty.log 60 START@1 RIGHT@3 A@6 A@10 A@14
	@grep -q "Nothing to load" $(T)/sim_load_empty.log && echo "loading an empty slot is handled OK"
	$(T)/host_sim $(DATA) $(T)/sim_book.log 180 START@1 SELECT@2 SELECT@5 SELECT@6 R@30 A@40 DOWN@42 DOWN@44 DOWN@46 A@60 LEFT@70 RIGHT@72 RIGHT@74 B@90 R@100 A@102 DOWN@104 A@106 B@110 R@120 R@140 RIGHT@144 A@160
	@grep -q "Search by: Name" $(T)/sim_book.log && grep -q " 5/24" $(T)/sim_book.log && grep -q "Search by: Flavor" $(T)/sim_book.log && grep -q " 20/24" $(T)/sim_book.log && grep -q "Search by: Type" $(T)/sim_book.log && grep -q "Spiced Tea" $(T)/sim_book.log && echo "recipe book: lists, pages, back to the list OK"
	@for c in "2 right Served:_A_Fedora|Served:_Plumfume" "8 right Served:_Rum" "8 wrong Served:_Absinthe"; do set -- $$c; rm -rf $(DATA)/sdmc/3ds/va11ds/save; args=`$(PY) tests/shelf_case.py $(DATA)/romfs $(DATA)/sdmc/3ds/va11ds/save $$1 $$2`; VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_shelf$$1$$2.log 60 START@1 $$args > /dev/null; tr ' ' '_' < $(T)/sim_shelf$$1$$2.log | grep -qE "$$3" || { echo "wrong bottle on day $$1, Stella $$2"; exit 1; }; done; echo "bottles on the shelf by day and by Stella's orders OK"
	$(T)/host_sim $(DATA) $(T)/sim_colors.log 120 START@1 SELECT@2 A@20 A@30 A@40 A@50 A@60 A@70 A@80
	@grep -q "ffe87e61" $(T)/sim_colors.log && echo "speaker name colours from the game's table OK"
	@pages=`awk -F'\t' '$$1=="music" && $$5!=""{n++; if($$2=="nightime_maneuvers")print int((n-1)/5)}' $(DATA)/romfs/audio.tsv`; args=""; i=0; while [ $$i -lt $$pages ]; do args="$$args R@$$((12+i*4))"; i=$$((i+1)); done; $(T)/host_sim $(DATA) $(T)/sim_titles.log 130 START@1 SELECT@2 SELECT@5 SELECT@6 SELECT@7 SELECT@8 $$args
	@grep -q "Nighttime Maneuvers" $(T)/sim_titles.log && echo "jukebox shows the game's own song titles OK"
	@for order in normal swapped; do rm -rf $(DATA)/sdmc/3ds/va11ds/save; args=`$(PY) tests/two_slot_case.py $(DATA)/romfs $$order $(DATA)/sdmc/3ds/va11ds/save 2>$(T)/meta_$$order.txt`; frames=`awk '/FRAMES/{print $$2}' $(T)/meta_$$order.txt`; VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/ts_$$order.log $$frames START@1 $$args || exit 1; done
	@$(PY) tests/compare_two_slot.py $(T)/ts_normal.log $(T)/ts_swapped.log
	@grep -q '^T .* Next$$' $(T)/ts_normal.log && grep -q '^T .* Serve$$' $(T)/ts_normal.log && echo "two drinks: the button says Next, then Serve OK"
	@$(T)/host_sim $(DATA) $(T)/ia.log 40 START@1 SELECT@2 SELECT@5 SELECT@6 T@20:50,99 T@25:50,159 > /dev/null; ice=`awk '$$1=="spr" && $$2=="icesprite"{print $$5}' $(DATA)/romfs/index.txt`; a1=`awk -v F=15 -v I=$$ice '$$1=="F"{on=($$2==F)} on && $$1=="I" && $$2=="ui0" && $$3==I{print $$7}' $(T)/ia.log`; a2=`awk -v F=30 -v I=$$ice '$$1=="F"{on=($$2==F)} on && $$1=="I" && $$2=="ui0" && $$3==I{print $$7}' $(T)/ia.log`; test "$$a1" = "0.35" && test "$$a2" = "1.00" && echo "Ice/Age icons faded when off, bright when on OK"
	@grep -q "A track 0 welcome_to_valhalla" $(T)/sim_juke.log && grep -q "A track 0 a_city_that_never_sleeps" $(T)/sim_juke.log && grep -q "a_city_that_never_sleeps" $(T)/sim_playlist.txt && echo "jukebox playlist editor OK (add, swap, Ready plays slot 1, playlist saved)"
	$(T)/host_sim $(DATA) $(T)/sim_totitle.log 160 START@1 A@5 A@32 A@48 X@60 A@80 A@82 START@100 A@110 > /dev/null
	@if grep "^MISSING" $(T)/sim_*.log | grep -v "book0" | sort | uniq -c | grep .; then echo "a picture was drawn while its art was not loaded"; exit 1; else echo "every picture drawn was loaded at the time OK"; fi
	@mkdir -p $(DATA)/sdmc/3ds/va11ds/save; for o in 0 4096; do rm -f $(DATA)/sdmc/3ds/va11ds/save/*; printf "VA11DS-SAVE 1\nwhen=1700000000\nday=2\nclient=0\nstage=1\nphase=2\npointer=0\ndrunk=-1\ntips=0\nearned=0\nfunds=100\nowned=$$o\nserved=0\nstage_set=0\nvolume=256\nend\n" > $(DATA)/sdmc/3ds/va11ds/save/slot01.sav; \
	  VA11_KEEP_SAVES=1 $(T)/host_sim $(DATA) $(T)/sim_mind$$o.log 1300 START@1 RIGHT@3 A@5 A@8 A@14 T@20:285,60 Y@60 $(foreach f,$(shell seq 70 2 1290),A@$(f)) $(foreach f,$(shell seq 101 100 1201),Y@$(f)) > /dev/null || exit 1; done
	@$(PY) tests/mind_case.py $(DATA)/romfs $(T)/sim_mind0.log $(T)/sim_mind4096.log
	@awk '/^M /&&$$2>m{m=$$2; w=$$3" in "FILENAME} END{if(m<20000||m>36000){print "picture memory: "m" KB with "w", the console has room for 36000"; exit 1} print "picture memory: "m" KB at most, it fits on the console OK"}' $(T)/sim_*.log $(T)/ts_*.log
	@if grep -h "^HIDDEN" $(T)/sim_*.log | sort | uniq -c | grep .; then echo "a picture was drawn behind another and would not show on the console"; exit 1; else echo "no picture hides behind another OK"; fi
	@echo "headless runs OK; view one with: $(PY) tools/render_log.py $(DATA) $(T)/sim_bar.log 399 shot.png"
test-drinks:
ifneq ($(WIN),)
	gcc -O2 -o $(T)/mixer_cli tests/mixer_cli.c source/mixer.c
	$(PY) tools/drinkvm.py $(WIN) $(T)/mixer_cli $(DATA)/romfs/drinks.tsv
endif
test-story:
ifneq ($(WIN),)
	gcc -O2 -o $(T)/story_cli tests/story_cli.c source/story.c
	$(PY) tools/storyvm.py $(WIN) $(T)/story_cli $(DATA)/romfs/story.tsv 6000
	gcc -O2 -o $(T)/endings_cli tests/test_endings.c source/endings.c source/bar.c source/story.c source/mixer.c source/script.c
	$(PY) tools/endingsvm.py $(WIN) $(T)/endings_cli
	gcc -O2 -o $(T)/book_cli tests/test_book.c source/book.c
	$(PY) tools/bookvm.py $(WIN) $(T)/book_cli
ifneq ($(WIN_RU),)
	$(PY) tools/bookvm.py $(WIN_RU) $(T)/book_cli rus
endif
	gcc -O2 -o $(T)/mind_cli tests/mind_cli.c source/shop.c
	$(PY) tools/mindvm.py $(WIN) $(T)/mind_cli $(DATA)/romfs/story.tsv
	gcc -O2 -o $(T)/tv_cli tests/test_extras.c source/extras.c
	$(PY) tools/tvvm.py $(WIN) $(T)/tv_cli
endif

clean:
	rm -rf build romfs $(TARGET).elf $(TARGET).3dsx $(TARGET).smdh
.PHONY: all clean test test-units test-app test-drinks test-story
