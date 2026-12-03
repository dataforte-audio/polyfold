# Polyfold - a polyphonic octave generator in the spirit of the EHX POG3.
#
# Built with DPF: one codebase -> LV2 (+ modgui), VST3, CLAP and a JACK
# standalone app.
#
# Targets:
#   make               build all formats into bin/
#   make NOUI=true     DSP only (build hosts without cairo/X11)
#   make FORMATS=vst3  only the listed formats, colon-separated
#   make install       install the LV2 bundle into $(INSTALL_DIR)
#   make install-all   also VST3 and CLAP into $(VST3_DIR) / $(CLAP_DIR)
#   make test          LV2 C-API test harness (DSP behaviour)
#   make test-clap     CLAP load/process smoke test
#   make test-ui       drive the real UI under Xvfb
#   make test-modgui   check the modgui in headless Chrome
#   make test-all      all of the above
#   make presets       regenerate plugins/Polyfold/Presets.hpp
#   make brand         regenerate plugins/Polyfold/BrandPath.hpp
#   make modgui        re-render the modgui images from the artwork
#   make screenshot    re-render screenshot.png from the artwork
#   make clean

PLUG    := polyfold
BUNDLE  := bin/$(PLUG).lv2

PREFIX      ?= /usr
INSTALL_DIR ?= $(PREFIX)/lib/lv2
VST3_DIR    ?= $(PREFIX)/lib/vst3
CLAP_DIR    ?= $(PREFIX)/lib/clap
BIN_DIR     ?= $(PREFIX)/bin

TARGETS ?= lv2_sep vst3 clap jack
ifneq ($(FORMATS),)
TARGETS := $(subst :, ,$(FORMATS))
endif
WITH_LV2 := $(if $(filter lv2 lv2_sep,$(TARGETS)),true,false)

TTL_GEN := dpf/utils/lv2_ttl_generator

.PHONY: screenshot all plugin ttl presets modgui brand install install-all test test-preset test-clap test-ui test-modgui test-all cpu clean distclean

all: ttl

# queried by the CI action before building
features:
	@echo "features: LV2 (DSP+UI+modgui), VST3, CLAP, JACK standalone"

dpf/Makefile.plugins.mk:
	git submodule update --init --recursive

$(TTL_GEN): dpf/Makefile.plugins.mk
	$(MAKE) -C dpf/utils/lv2-ttl-generator

plugin: dpf/Makefile.plugins.mk
	$(MAKE) -C plugins/Polyfold NOUI=$(NOUI) TARGETS="$(TARGETS)"

ifeq ($(WITH_LV2),true)
ttl: plugin $(TTL_GEN) modgui
	EXE_WRAPPER="$(EXE_WRAPPER)" dpf/utils/generate-ttl.sh bin
	sed -i.bak -e 's/lv2:symbol "lv2_in"/lv2:symbol "in"/' \
	           -e 's/lv2:symbol "lv2_out_l"/lv2:symbol "out_l"/' \
	           -e 's/lv2:symbol "lv2_out_r"/lv2:symbol "out_r"/' $(BUNDLE)/$(PLUG)_dsp.ttl
	rm -f $(BUNDLE)/$(PLUG)_dsp.ttl.bak
	rm -rf $(BUNDLE)/modgui
	cp -r modgui $(BUNDLE)/modgui
	mv $(BUNDLE)/modgui/modgui.ttl $(BUNDLE)/modgui.ttl
	cp LICENSE LICENSE-TONE3000 $(BUNDLE)/
else
ttl: plugin
	@echo "TARGETS=$(TARGETS): no LV2 bundle, skipping the TTL step"
endif

presets:
	python3 tools/gen_presets.py presets/polyfold.json plugins/Polyfold/Presets.hpp

brand:
	python3 tools/gen_brand.py --font Bitcount --text dataforte --ns pf_brand --out BrandPath.hpp

build/render_modgui: tools/render_modgui.cpp plugins/Polyfold/Artwork.hpp plugins/Polyfold/Presets.hpp
	mkdir -p build
	$(CXX) -O2 -std=c++17 -Wall -o $@ $< $$(pkg-config --cflags --libs cairo)

modgui: build/render_modgui
	mkdir -p modgui
	build/render_modgui modgui

screenshot: build/render_modgui
	build/render_modgui --ui-preview screenshot.png 1.5

install: ttl
	mkdir -p "$(DESTDIR)$(INSTALL_DIR)"
	rm -rf "$(DESTDIR)$(INSTALL_DIR)/$(PLUG).lv2"
	cp -r $(BUNDLE) "$(DESTDIR)$(INSTALL_DIR)/"

install-all: install
	mkdir -p "$(DESTDIR)$(VST3_DIR)" "$(DESTDIR)$(CLAP_DIR)" "$(DESTDIR)$(BIN_DIR)"
	rm -rf "$(DESTDIR)$(VST3_DIR)/$(PLUG).vst3"
	cp -r bin/$(PLUG).vst3 "$(DESTDIR)$(VST3_DIR)/"
	cp bin/$(PLUG).clap "$(DESTDIR)$(CLAP_DIR)/"
	cp bin/$(PLUG) "$(DESTDIR)$(BIN_DIR)/$(PLUG)"

test: ttl
	mkdir -p build
	$(CC) -O2 -std=c11 -Idpf/distrho/src -o build/polyfold_test tests/polyfold_test.c -ldl -lm
	build/polyfold_test $(CURDIR)/$(BUNDLE)/$(PLUG)_dsp.so

test-preset:
	mkdir -p build
	$(CXX) -O2 -std=c++17 -Iplugins/Polyfold -o build/preset_match tests/preset_match.cpp
	build/preset_match

test-clap: ttl
	mkdir -p build
	$(CC) -O2 -std=c11 -Idpf/distrho/src -o build/clap_check tests/clap_check.c -ldl -lm
	build/clap_check bin/$(PLUG).clap net.dataforte.$(PLUG) 78 $(if $(filter true,$(NOUI)),nogui)

test-ui: ttl
	mkdir -p build/ui-shots
	$(CC) -O2 -o build/ui_test tests/ui_test.c -ldl -lm -lX11 -lXtst
	xvfb-run -a -s "-screen 0 1400x1400x24" build/ui_test \
	  $(CURDIR)/$(BUNDLE)/$(PLUG)_ui.so http://dataforte.net/plugins/$(PLUG) \
	  $(CURDIR)/$(BUNDLE)/ 1260x580 portmap:lv2_enabled=82 \
	  size:1260x580 shot:build/ui-shots/default.png \
	  set:5=0 set:6=10 set:25=1 shot:build/ui-shots/host-values.png \
	  drag:100,210,-60 expect:18\>5 \
	  wheel:372.5,100,3 expect:11\>5 \
	  click:967.5,505 expect:25=0 \
	  click:1052.5,137.5 expect:29=1 \
	  click:180,400 expect:82=0 \
	  click:180,400 expect:82=1 \
	  dclick:100,210 expect:18=5 \
	  click:286,73 expect:5=5 expect:8=2 \
	  click:256,73 expect:5=10 expect:8=0 \
	  wheel:175,100,-1 expect:5=5 \
	  wheel:175,100,1 expect:5=10 \
	  program:0,1 shot:build/ui-shots/preset.png \
	  resize:1008x464 size:1008x464 shot:build/ui-shots/1008x464.png \
	  resize:630x290 shot:build/ui-shots/630x290-letterbox.png

test-modgui: build/render_modgui modgui ttl
	python3 tests/modgui_ports_check.py $(BUNDLE)/$(PLUG)_dsp.ttl modgui/icon.html
	build/render_modgui --preview build/modgui-ref.png 1.6 > /dev/null
	python3 tests/modgui_check.py modgui build build/modgui-ref.png \
	  dry=10:0:10 sub2=0:0:10 sub1=0:0:10 fifth=0:0:10 oct1=0:0:10 oct2=0:0:10 \
	  dry_pan=5:0:10 sub2_pan=5:0:10 sub1_pan=5:0:10 fifth_pan=5:0:10 \
	  oct1_pan=5:0:10 oct2_pan=5:0:10 input=4:0:10 master=5:0:10 \
	  attack=0:0:10 filter=10:0:10 q=0:0:10 env=0:-5:5 detune=0:0:10 \
	  spread=0:0:10 dry_attack=0:0:1 dry_filter=0:0:1 dry_detune=0:0:1 \
	  focus=0:0:1 filter_mode=0:0:2 led=on

test-all: test test-preset test-clap test-ui test-modgui

cpu:
	mkdir -p build
	$(CXX) -O3 -ffast-math -std=c++11 -Iplugins/Polyfold -o build/polyfold_cpu \
	  tests/polyfold_cpu.cpp plugins/Polyfold/PolyfoldEngine.cpp plugins/Polyfold/PitchSplicer.cpp
	build/polyfold_cpu

clean:
	$(MAKE) -C plugins/Polyfold clean

# --- website fragment -------------------------------------------------------
# site/ holds the page data (plugin.json, body.md) plus a hero render and one
# image per preset, generated from the artwork. `make site-check` compares a
# digest of the inputs with site/.render-stamp, so a fragment that no longer
# matches its artwork fails CI without needing a renderer.
site: build/render_modgui
	python3 tools/gen_site.py

site-check:
	python3 tools/gen_site.py --check

.PHONY: site site-check
