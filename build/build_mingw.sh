#!/bin/sh
# KaraEnv — MinGW-w64 빌드 (리눅스 크로스 / MSYS2 공통)
set -e
CXX=${CXX:-$(command -v x86_64-w64-mingw32-g++ || echo g++)}
WINDRES=${WINDRES:-$(command -v x86_64-w64-mingw32-windres || echo windres)}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
I="$ROOT/third_party/imgui"
OUT=${OUT:-$ROOT/KaraEnv.exe}
OBJ="$ROOT/build/obj"; mkdir -p "$OBJ" "$(dirname "$OUT")"
# -ffile-prefix-map: 실행 파일 안의 소스 경로(MeCab 오류 문구 등)에 빌드한 컴퓨터의 폴더 이름이 남지 않게
PFX="-ffile-prefix-map=$ROOT/="
CXXFLAGS="-std=c++17 -O2 -DNDEBUG $PFX -I$I -I$ROOT/third_party -I$ROOT/src"
SRCS="src/win/main_win.cpp src/win/media.cpp src/win/youtube.cpp src/win/lyrics_win.cpp src/win/japanese_win.cpp src/win/thumb_win.cpp src/win/video_ff.cpp src/win/updater.cpp src/gui.cpp src/i18n.cpp src/app_common.cpp src/jp_mecab.cpp src/vocal_sep.cpp src/win/remote_server.cpp src/win/remote_net.cpp third_party/qrcodegen/qrcodegen.cpp"
IMGUI="imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp imgui_impl_win32.cpp imgui_impl_dx11.cpp"
pids=""; n=0; JOBS=${JOBS:-3}
throttle() { n=$((n+1)); if [ $n -ge $JOBS ]; then for p in $pids; do wait $p; done; pids=""; n=0; fi; }
for s in $SRCS; do o="$OBJ/$(basename $s .cpp).o"; $CXX $CXXFLAGS -c "$ROOT/$s" -o "$o" & pids="$pids $!"; throttle; done
for s in $IMGUI; do o="$OBJ/$(basename $s .cpp).o"; [ -f "$o" ] || { $CXX $CXXFLAGS -c "$I/$s" -o "$o" & pids="$pids $!"; throttle; }; done
# MeCab (일본어 형태소 분석, BSD) — 한 번만 컴파일
M="$ROOT/third_party/mecab"
for s in char_property connector context_id dictionary dictionary_rewriter feature_index iconv_utils lbfgs learner_tagger libmecab nbest_generator param string_buffer tagger tokenizer utils viterbi writer dictionary_generator dictionary_compiler eval learner; do
  o="$OBJ/mecab_$s.o"; [ -f "$o" ] || { $CXX -std=c++17 -O2 -w $PFX -DHAVE_CONFIG_H -DDIC_VERSION=102 -DMECAB_STATIC -DNDEBUG -I"$M" -c "$M/$s.cpp" -o "$o" & pids="$pids $!"; throttle; }
done
for p in $pids; do wait $p; done
# 버전 정보(app.rc)는 매번 다시 만듦 — 실행 파일의 제품 이름·버전이 늘 현재 버전과 같게
(cd "$ROOT/src/win" && $WINDRES app.rc -O coff -o "$ROOT/build/obj/app.res.o")
$CXX -static -s -mwindows -municode -o "$OUT" "$OBJ"/*.o \
  -ld3d11 -ldxgi -ld3dcompiler -lole32 -loleaut32 -luuid -lcomdlg32 -lshell32 -lmfplat -lmfreadwrite -lmfuuid -lurlmon -lwinhttp -ldwmapi -limm32 -lgdi32 -luser32 -lpropsys -ladvapi32 -lwindowscodecs -lwininet -lbcrypt -lversion -lws2_32 -liphlpapi
echo "built $OUT"
