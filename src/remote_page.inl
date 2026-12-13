// remote_page.inl — 리모컨 웹 페이지 (한 파일: HTML·CSS·JS)
//  · 휴대폰: 아래 탭 / 넓은 화면(PC·태블릿 가로): 왼쪽 '재생' 고정 + 오른쪽 탭
//  · 테마: 기기 설정 따름 · 다크 · 라이트 (이 브라우저에 기억)
//  · 싱크 가사: 서버가 보낸 재생 위치에서 시계를 이어 가며(보간) 글자마다 칠함 → 프로그램처럼 부드럽게
//  · 화면 글자는 서버 상태의 ui 에서 가져와 KaraEnv 의 화면 언어를 따름
static const char kRemotePage[] = R"KRP(<!doctype html>
<html lang="ko" data-theme="dark">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="color-scheme" content="dark light">
<meta name="theme-color" content="#0C0C0E">
<meta name="apple-mobile-web-app-capable" content="yes">
<title>KaraEnv</title>
<style>
:root{
 --r-card:20px;--r-ctl:12px;--gap:16px;--pad:20px;--h-ctl:44px;--h-row:52px;
 --acc:#3B8BFF;--acc-ink:#fff;--ok:#34C779;--bad:#FF6B5E;
 --font:system-ui,-apple-system,"Segoe UI","Apple SD Gothic Neo","Malgun Gothic","Noto Sans KR",sans-serif;
}
[data-theme=dark]{--bg:#0C0C0E;--surface:#17171B;--surface2:#212127;--surface3:#2B2B32;--line:#2C2C33;--text:#F3F3F6;--dim:#A3A3AE;--faint:#6E6E79;--inv:#F3F3F6;--inv-ink:#0C0C0E;--shadow:none;--hdr:rgba(12,12,14,.86)}
[data-theme=light]{--bg:#F2F2F6;--surface:#FFFFFF;--surface2:#F0F0F4;--surface3:#E4E4EA;--line:#E3E3E9;--text:#16161A;--dim:#5E5E69;--faint:#8D8D98;--inv:#16161A;--inv-ink:#fff;--shadow:0 1px 2px rgba(20,20,30,.06),0 4px 16px rgba(20,20,30,.05);--hdr:rgba(242,242,246,.86)}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;background:var(--bg);color:var(--text);font-family:var(--font);font-size:15px;line-height:1.4;-webkit-text-size-adjust:100%}
body{min-height:100dvh}
button{font:inherit;color:inherit;background:none;border:0;padding:0;cursor:pointer}
button:disabled{cursor:default;opacity:.4}
input{font:inherit;color:var(--text)}
:focus-visible{outline:2px solid var(--acc);outline-offset:2px}
svg{display:block;flex:none}
/* ---------- 틀 */
header{position:sticky;top:0;z-index:30;padding-top:env(safe-area-inset-top);background:var(--hdr);backdrop-filter:saturate(1.4) blur(14px);-webkit-backdrop-filter:saturate(1.4) blur(14px);border-bottom:1px solid var(--line)}
.hdr-in{max-width:1320px;height:56px;margin:0 auto;padding:0 12px 0 16px;display:flex;align-items:center;gap:10px}
.brand{display:flex;align-items:center;gap:10px;font-weight:700;font-size:17px;letter-spacing:-.02em}
.brand small{font-weight:500;font-size:12px;color:var(--faint);letter-spacing:0}
.hdr-r{margin-left:auto;display:flex;align-items:center;gap:4px}
.pill{display:inline-flex;align-items:center;gap:6px;height:30px;padding:0 12px;border-radius:15px;background:var(--surface2);color:var(--dim);font-size:12px;font-weight:600}
.pill i{width:7px;height:7px;border-radius:50%;background:var(--bad)}
.pill.on i{background:var(--ok)}
.pill.role{color:var(--text);gap:5px;padding:0 11px}
.pill.role svg{width:14px;height:14px;color:var(--dim)}
.pill.role.r2{background:var(--inv);color:var(--inv-ink)}.pill.role.r2 svg{color:var(--inv-ink)}
[data-role="0"] .usr,[data-role="0"] .adm,[data-role="1"] .adm{display:none!important}
[data-role="0"] .quick,[data-role="1"] .quick{grid-template-columns:repeat(2,1fr)}
.static-tag{pointer-events:none}
.role-note{display:flex;gap:10px;align-items:flex-start;margin-top:14px;padding:12px 14px;border-radius:14px;background:var(--surface2);color:var(--dim);font-size:13px;line-height:1.45}
.role-note svg{flex:none;width:18px;height:18px;margin-top:1px;color:var(--faint)}
input[type=range]:disabled{cursor:default}
input[type=range]:disabled::-webkit-slider-thumb{opacity:0}
input[type=range]:disabled::-moz-range-thumb{opacity:0}
.ibtn{width:40px;height:40px;border-radius:20px;display:inline-flex;align-items:center;justify-content:center;color:var(--dim)}
.ibtn:hover{background:var(--surface2);color:var(--text)}
.ibtn svg{width:20px;height:20px}
#banner{display:none;max-width:1320px;margin:12px auto 0;padding:12px 14px;border-radius:var(--r-ctl);background:color-mix(in srgb,var(--bad) 14%,var(--surface));color:var(--text);font-size:13px}
@media (max-width:1351px){#banner{margin:12px 16px 0}}
main{max-width:1320px;margin:0 auto;padding:16px 16px calc(88px + env(safe-area-inset-bottom))}
.tabs{position:fixed;z-index:30;left:0;right:0;bottom:0;display:grid;grid-template-columns:repeat(4,1fr);height:calc(64px + env(safe-area-inset-bottom));padding-bottom:env(safe-area-inset-bottom);background:var(--hdr);backdrop-filter:saturate(1.4) blur(14px);-webkit-backdrop-filter:saturate(1.4) blur(14px);border-top:1px solid var(--line)}
.tabs button{display:flex;flex-direction:column;align-items:center;justify-content:center;gap:3px;color:var(--faint);font-size:11px;font-weight:600}
.tabs button svg{width:24px;height:24px}
.tabs button.sel{color:var(--text)}
.view{display:none}.view.sel{display:flex;flex-direction:column;gap:var(--gap)}
/* ---------- 카드 · 제목 · 줄 */
.card{background:var(--surface);border-radius:var(--r-card);padding:var(--pad);box-shadow:var(--shadow);min-width:0}
.card-h{display:flex;align-items:center;gap:10px;min-height:32px;margin:-4px 0 10px}
.card-h h2{margin:0;font-size:16px;font-weight:700;letter-spacing:-.01em;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.card-h .aside{margin-left:auto;display:flex;align-items:center;gap:8px;flex:none}
.count{font-size:13px;color:var(--faint);font-weight:600;font-variant-numeric:tabular-nums}
.rows>*+*{border-top:1px solid var(--line)}
.row{display:flex;align-items:center;gap:12px;min-height:var(--h-row)}
.row .lb{flex:1;min-width:0}
.row .lb b{font-weight:700}
.sub{font-size:13px;color:var(--faint)}
.mt8{margin-top:8px}.mt12{margin-top:12px}.mt16{margin-top:16px}
.lbl{display:block;font-size:12px;font-weight:700;color:var(--faint);letter-spacing:.02em;margin:0 0 8px}
.lbl.mt16{margin-top:20px}
/* ---------- 버튼 */
.btn{display:inline-flex;align-items:center;justify-content:center;gap:6px;height:var(--h-ctl);padding:0 18px;border-radius:calc(var(--h-ctl)/2);background:var(--surface2);color:var(--text);font-weight:600;font-size:14px;white-space:nowrap}
.btn:hover{background:var(--surface3)}
.btn.pri{background:var(--inv);color:var(--inv-ink)}
.btn.acc{background:var(--acc);color:var(--acc-ink)}
.btn.sm{height:34px;padding:0 14px;font-size:13px}
.btn svg{width:18px;height:18px}
.btn.sm svg{width:15px;height:15px}
.btn:active,.ibtn:active,.play:active,.qplay:active,.chip:active,.tag:active{transform:scale(.96)}
/* 스위치 */
.sw{position:relative;width:50px;height:30px;border-radius:15px;background:var(--surface3);flex:none;transition:background .18s}
.sw::after{content:"";position:absolute;top:3px;left:3px;width:24px;height:24px;border-radius:50%;background:#fff;box-shadow:0 1px 3px rgba(0,0,0,.25);transition:transform .18s}
.sw.on{background:var(--acc)}.sw.on::after{transform:translateX(20px)}
/* 나눔 칸 (segmented) */
.seg{display:grid;grid-auto-flow:column;grid-auto-columns:1fr;gap:4px;padding:4px;border-radius:var(--r-ctl);background:var(--surface2)}
.seg button{min-height:36px;padding:6px 8px;border-radius:9px;font-size:13px;font-weight:600;line-height:1.2;color:var(--dim);word-break:keep-all;overflow-wrap:anywhere}
.seg button.sel{background:var(--surface);color:var(--text);box-shadow:0 1px 3px rgba(0,0,0,.16)}
[data-theme=dark] .seg button.sel{background:var(--surface3)}
.seg.wrap{grid-auto-flow:row;grid-template-columns:repeat(auto-fill,minmax(96px,1fr))}
/* 슬라이더 */
.sl{display:grid;grid-template-columns:minmax(72px,104px) minmax(0,1fr) 68px;align-items:center;gap:12px;min-height:44px}
.sl .n{font-size:14px;color:var(--dim);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.sl .v{font-size:13px;color:var(--dim);text-align:right;font-variant-numeric:tabular-nums;white-space:nowrap}
.sl.stack{grid-template-columns:minmax(0,1fr) auto;grid-template-areas:"n v" "r r";row-gap:2px;padding-top:6px}
.sl.stack .n{grid-area:n;white-space:normal}.sl.stack .v{grid-area:v}.sl.stack input{grid-area:r}
input[type=range]{-webkit-appearance:none;appearance:none;width:100%;height:32px;margin:0;background:transparent;--f:0%}
input[type=range]::-webkit-slider-runnable-track{height:4px;border-radius:2px;background:linear-gradient(90deg,var(--inv) var(--f),var(--surface3) var(--f))}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:22px;height:22px;margin-top:-9px;border-radius:50%;background:#fff;box-shadow:0 1px 4px rgba(0,0,0,.35),0 0 0 1px rgba(0,0,0,.06)}
input[type=range]::-moz-range-track{height:4px;border-radius:2px;background:var(--surface3)}
input[type=range]::-moz-range-progress{height:4px;border-radius:2px;background:var(--inv)}
input[type=range]::-moz-range-thumb{width:22px;height:22px;border:0;border-radius:50%;background:#fff;box-shadow:0 1px 4px rgba(0,0,0,.35)}
/* ---------- 재생 */
.np{display:grid;grid-template-columns:64px minmax(0,1fr);gap:14px;align-items:center}
.art{width:64px;height:64px;border-radius:14px;background:#0B0B0D center/cover no-repeat;display:flex;align-items:center;justify-content:center;overflow:hidden}
.art svg{width:40px;height:40px}
.ttl{font-size:17px;font-weight:700;line-height:1.3;letter-spacing:-.01em;display:-webkit-box;-webkit-line-clamp:2;-webkit-box-orient:vertical;overflow:hidden;word-break:break-word}
.meta{margin-top:3px;font-size:13px;color:var(--faint);white-space:nowrap;overflow:hidden;text-overflow:ellipsis;min-height:18px}
.stage{--lyh:172px;--lyk:1;--lyf:clamp(16px,calc(var(--lyh)*.128),76px);position:relative;margin-top:16px;height:var(--lyh);border-radius:16px;overflow:hidden;background:radial-gradient(120% 90% at 50% 0%,#1B2A5A 0%,#0A1027 55%,#05070F 100%);display:flex;flex-direction:column;justify-content:center;align-items:center;gap:6px;padding:16px 18px;text-align:center}
.stage .ln{font-size:calc(var(--lyf)*var(--lyk)*var(--fit,1));font-weight:800;line-height:1.32;color:#fff;max-width:100%;word-break:keep-all;overflow-wrap:anywhere;transition:opacity .22s,transform .22s}
.stage .ln span,.stage .rb span{background:linear-gradient(90deg,#4C9BFF var(--f,0%),#FFFFFF var(--f,0%));-webkit-background-clip:text;background-clip:text;color:transparent}
.stage.tri{--lyk:.82}
.stage .ln:lang(ja),.stage .nx:lang(ja){font-family:"Hiragino Sans","Hiragino Kaku Gothic ProN","Yu Gothic UI","Yu Gothic","Meiryo","Noto Sans JP",var(--font)}
.stage ruby{ruby-position:over;ruby-align:center}
.stage .ln ruby{line-height:1}
.stage rt{font-size:.42em;font-weight:700;line-height:1.1;letter-spacing:0;text-align:center;padding-bottom:.08em}
.stage .ln.hasfu{line-height:1.6}
.stage .rb{font-size:calc(var(--lyf)*var(--lyk)*.5*var(--fit,1));font-weight:700;color:#BFD0FF;min-height:1.2em;line-height:1.3;max-width:100%;word-break:keep-all;overflow-wrap:anywhere}
.stage .rb:empty{display:none}
.stage .nx{margin-top:4px;font-size:calc(var(--lyf)*var(--lyk)*.62*var(--fit,1));font-weight:600;color:#7F8AB0;word-break:keep-all;overflow-wrap:anywhere;max-width:100%;min-height:1.3em;line-height:1.35}
.stage .nx.hasfu{line-height:1.65}
.stage .nxr{font-size:calc(var(--lyf)*var(--lyk)*.38*var(--fit,1));font-weight:600;color:#6C7699;line-height:1.3;max-width:100%;word-break:keep-all;overflow-wrap:anywhere;margin-top:-2px}
.stage .nxr:empty{display:none}
.stage .nx rt{color:#6C7699}
/* 가사 창 도구: 크기 · 전체 화면 */
.lytools{position:absolute;top:8px;right:8px;display:flex;gap:4px;z-index:2;opacity:0;pointer-events:none;transition:opacity .25s}
.stage.tools .lytools,.lytools:focus-within{opacity:1;pointer-events:auto}
@media (hover:hover){.stage:hover .lytools{opacity:1;pointer-events:auto}}
.lytools button{width:32px;height:32px;border-radius:16px;display:flex;align-items:center;justify-content:center;color:#DCE4FF;background:rgba(255,255,255,.08);-webkit-backdrop-filter:blur(8px);backdrop-filter:blur(8px)}
.lytools button:hover{background:rgba(255,255,255,.16)}
.lytools svg{width:18px;height:18px}
.grip{position:absolute;left:50%;bottom:0;transform:translateX(-50%);width:72px;height:22px;display:flex;align-items:center;justify-content:center;cursor:ns-resize;touch-action:none;z-index:2}
.grip i{width:36px;height:4px;border-radius:2px;background:rgba(255,255,255,.22);transition:background .15s,width .15s}
.grip:hover i,.grip.on i{background:rgba(255,255,255,.5);width:44px}
.fsbar{display:none}
/* 전체 화면 */
.stage.fs{position:fixed;inset:0;z-index:300;margin:0;height:auto;border-radius:0;padding:max(64px,env(safe-area-inset-top)) max(6vw,env(safe-area-inset-right)) max(88px,env(safe-area-inset-bottom)) max(6vw,env(safe-area-inset-left));--lyf:clamp(22px,min(6.2vw,10.5vh),120px);gap:1.2vh}
.stage.fs .grip{display:none}
.stage.fs .lytools{top:max(14px,env(safe-area-inset-top));right:max(14px,env(safe-area-inset-right));opacity:1;pointer-events:auto}
.stage.fs .lytools button{width:44px;height:44px;border-radius:22px}
.stage.fs .lytools svg{width:22px;height:22px}
.stage.fs .fsbar{display:grid;position:absolute;left:0;right:0;bottom:0;padding:0 max(6vw,env(safe-area-inset-left)) max(18px,env(safe-area-inset-bottom));grid-template-columns:auto minmax(0,1fr) auto;gap:16px;align-items:center;color:#C9D4F5;z-index:2}
.stage.fs .fsttl{position:absolute;left:max(6vw,env(safe-area-inset-left));right:200px;top:max(22px,env(safe-area-inset-top));text-align:left;font-size:15px;font-weight:700;color:#C9D4F5;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;display:block}
.fsttl{display:none}
.fsbar .pbtn{width:52px;height:52px;border-radius:26px;background:#fff;color:#0B0B0D;display:flex;align-items:center;justify-content:center}
.fsbar .pbtn svg{width:24px;height:24px}
.fsbar .bar{height:4px;border-radius:2px;background:rgba(255,255,255,.18);overflow:hidden}
.fsbar .bar i{display:block;height:100%;width:0;background:#fff;border-radius:2px}
.fsbar .tm{font-size:13px;font-variant-numeric:tabular-nums;color:#9AA6CC}
.stage.fs.idle .lytools,.stage.fs.idle .fsbar,.stage.fs.idle .fsttl{opacity:0;pointer-events:none}
.stage.fs .lytools,.stage.fs .fsbar,.stage.fs .fsttl{transition:opacity .35s}
.stage.fs.idle{cursor:none}
body.fsmode{overflow:hidden}
body.fsmode .left{z-index:400}
.stage .empty{color:#7F8AB0;font-size:14px;font-weight:600}
.stage.swap .ln{opacity:0;transform:translateY(6px)}
.prog{margin-top:14px}
.times{display:flex;justify-content:space-between;margin-top:2px;font-size:12px;color:var(--faint);font-variant-numeric:tabular-nums}
.transport{display:grid;grid-template-columns:repeat(5,1fr);align-items:center;justify-items:center;margin-top:6px}
.transport .ibtn{width:48px;height:48px;border-radius:24px;color:var(--text)}
.transport .ibtn svg{width:24px;height:24px}
.play{width:64px;height:64px;border-radius:32px;background:var(--inv);color:var(--inv-ink);display:inline-flex;align-items:center;justify-content:center}
.play svg{width:28px;height:28px}
.quick{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;margin-top:14px}
.quick .btn{width:100%;padding:0 8px;font-size:13px}
.quick .btn.rec svg{color:var(--bad)}
.quick .btn.rec.on{background:var(--bad);color:#fff}.quick .btn.rec.on svg{color:#fff}
.steppers{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.step{display:grid;grid-template-columns:44px minmax(0,1fr) 44px;align-items:center;height:64px;padding:0 6px;border-radius:14px;background:var(--surface2)}
.step .ibtn{width:44px;height:44px;border-radius:22px;color:var(--text)}
.step .ibtn:hover{background:var(--surface3)}
.step .c{text-align:center;line-height:1.15;min-width:0}
.step .c small{display:block;font-size:11px;font-weight:700;color:var(--faint);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.step .c b{font-size:18px;font-variant-numeric:tabular-nums}
.score{display:grid;grid-template-columns:auto minmax(0,1fr);gap:20px;align-items:center}
.score .big{font-size:36px;font-weight:800;font-variant-numeric:tabular-nums;line-height:1;margin-top:4px}
.meters{display:grid;gap:10px}
.meter{display:grid;grid-template-columns:32px 1fr;align-items:center;gap:8px;font-size:11px;color:var(--faint);font-weight:700}
.meter div{height:4px;border-radius:2px;background:var(--surface3);overflow:hidden}
.meter i{display:block;height:100%;width:0;background:var(--ok);transition:width .1s linear}
.meter.o i{background:var(--acc)}
/* ---------- 예약 목록 */
.search{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:8px}
.search input{height:48px;min-width:0;border-radius:var(--r-ctl);border:1px solid var(--line);background:var(--surface2);padding:0 14px;font-size:15px;outline:none;-webkit-appearance:none;appearance:none}
.search input:focus{border-color:var(--acc);background:var(--surface)}
.search .btn{height:48px;border-radius:var(--r-ctl)}
.hit,.qi{display:grid;align-items:center;gap:12px;padding:12px 0}
.hit{grid-template-columns:128px minmax(0,1fr) auto}
.plbar{display:grid;grid-template-columns:minmax(0,1fr) auto auto;gap:8px;align-items:center;margin-bottom:6px}
.plbar span{font-size:14px;font-weight:600}
.pllist{max-height:min(60vh,560px);overflow:auto;margin:0 -8px;padding:0 8px;overscroll-behavior:contain}
.pli{display:grid;grid-template-columns:24px 64px minmax(0,1fr) auto;gap:12px;align-items:center;width:100%;padding:8px 0;text-align:left;border-radius:12px;color:inherit;background:none}
.pli:not(:disabled):hover{background:var(--surface2)}
.pli.na{opacity:.45}
.pli .ck{width:22px;height:22px;border-radius:7px;border:1.5px solid var(--dim);display:flex;align-items:center;justify-content:center;margin-left:4px}
.pli .ck.on{background:var(--inv);border-color:var(--inv);color:var(--inv-ink)}
.pli .ck svg{width:16px;height:16px}
.pli .ck.sk{border:0}
.pli .th{width:64px;height:36px;border-radius:8px;overflow:hidden;background:var(--surface2);display:block}
.pli .th img{width:100%;height:100%;object-fit:cover;display:block}
.pli .tx{min-width:0;display:block}
.pli .t2{display:block;font-size:14px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.pli .ch{display:block;margin-top:3px;font-size:12px;color:var(--faint);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.pli .du{font-size:12px;color:var(--dim);font-variant-numeric:tabular-nums;padding-right:4px}
.plgo{width:100%;margin-top:12px;height:var(--h-ctl)}
.th{position:relative;width:100%;aspect-ratio:16/9;border-radius:10px;background:var(--surface2) center/cover no-repeat;overflow:hidden}
.th .d{position:absolute;right:5px;bottom:5px;padding:1px 6px;border-radius:5px;background:rgba(0,0,0,.72);color:#fff;font-size:11px;font-weight:700;font-variant-numeric:tabular-nums}
.t2{font-weight:600;line-height:1.35;display:-webkit-box;-webkit-line-clamp:2;-webkit-box-orient:vertical;overflow:hidden;word-break:break-word}
.hit .ch{margin-top:4px;font-size:13px;color:var(--faint);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.hit .acts{display:grid;grid-template-columns:1fr;gap:6px;width:112px}
.hit .acts .btn{width:100%;padding:0 10px}
.qi{grid-template-columns:44px 96px minmax(0,1fr) 40px}
[data-role="1"] .qi{grid-template-columns:44px 96px minmax(0,1fr)}
[data-role="0"] .qi{grid-template-columns:96px minmax(0,1fr)}
.qplay{width:44px;height:44px;border-radius:22px;background:var(--surface2);display:inline-flex;align-items:center;justify-content:center;color:var(--text)}
.qplay svg{width:20px;height:20px;margin-left:2px}
.qi.cur .qplay{background:var(--acc);color:#fff}
.qi.cur .t2{color:var(--acc)}
.qi .st{margin-top:3px;font-size:12px;color:var(--faint);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.qi .bar{height:3px;border-radius:2px;background:var(--surface3);margin-top:6px;overflow:hidden}
.qi .bar i{display:block;height:100%;width:0;background:var(--acc);transition:width .2s}
.qi .tags{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px}
.tag{display:inline-flex;align-items:center;height:28px;padding:0 11px;border-radius:14px;background:var(--surface2);color:var(--dim);font-size:12px;font-weight:700}
.tag.on{background:var(--inv);color:var(--inv-ink)}
.tag.warn{background:color-mix(in srgb,var(--bad) 18%,var(--surface2));color:var(--text)}
.mini-seg{display:inline-grid;grid-auto-flow:column;gap:2px;height:28px;padding:2px;border-radius:14px;background:var(--surface2)}
.mini-seg button{height:24px;padding:0 10px;border-radius:12px;font-size:12px;font-weight:700;color:var(--dim)}
.mini-seg button.sel{background:var(--inv);color:var(--inv-ink)}
.more{position:relative}
.menu{position:absolute;right:0;top:44px;z-index:20;min-width:160px;padding:6px;border-radius:14px;background:var(--surface);box-shadow:0 10px 32px rgba(0,0,0,.28);border:1px solid var(--line);display:none}
.menu.open{display:block}
.menu button{display:flex;align-items:center;gap:10px;width:100%;height:40px;padding:0 10px;border-radius:9px;font-size:14px;text-align:left;white-space:nowrap}
.menu button:hover{background:var(--surface2)}
.menu button svg{width:18px;height:18px;color:var(--dim)}
.menu button.danger{color:var(--bad)}.menu button.danger svg{color:var(--bad)}
#qres:empty{display:none}
.empty-note{padding:28px 0;text-align:center;color:var(--faint);font-size:14px}
.sk{background:linear-gradient(100deg,var(--surface2) 30%,var(--surface3) 50%,var(--surface2) 70%);background-size:300% 100%;animation:sh 1.4s linear infinite;border-radius:8px}
@keyframes sh{from{background-position:100% 0}to{background-position:0 0}}
/* ---------- 보컬 · 화면 */
.chips{display:grid;grid-template-columns:repeat(auto-fill,minmax(104px,1fr));gap:8px}
.chip{height:40px;padding:0 10px;border-radius:12px;background:var(--surface2);color:var(--dim);font-size:13px;font-weight:700;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.chip.sel{background:var(--inv);color:var(--inv-ink)}
.fx-grid{display:grid;grid-template-columns:1fr;gap:var(--gap)}
.ls-st{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:12px;align-items:center;margin-top:12px}
.ls-st .msg{font-size:13px;color:var(--dim);min-width:0}
.ls-st .msg small{display:block;margin-top:2px;font-size:12px;color:var(--faint)}
.ls-st .msg.bad{color:var(--bad)}
.ls-bar{height:4px;border-radius:2px;background:var(--surface3);overflow:hidden;margin-top:8px}
.ls-bar i{display:block;height:100%;background:var(--acc);transition:width .25s}
.mbtn{display:inline-flex;align-items:center;gap:6px}
.mbtn.on{background:var(--inv);color:var(--inv-ink)}
.ls-vol{margin-top:6px}
.ls-sync{display:grid;grid-template-columns:minmax(0,1fr) 44px 76px 44px;gap:6px;align-items:center;margin-top:12px}
.ls-sync span{font-size:13px;color:var(--dim)}
.ls-sync b{text-align:center;font-size:14px;font-variant-numeric:tabular-nums}
.ls-sync .ibtn{width:44px;height:36px;border-radius:12px;background:var(--surface2)}
.fsbar .fsm{width:44px;height:44px;border-radius:22px;display:none;align-items:center;justify-content:center;color:#DCE4FF;background:rgba(255,255,255,.1)}
.fsbar .fsm svg{width:22px;height:22px}
.fsbar.ls{grid-template-columns:auto auto minmax(0,1fr) auto}
[data-role="0"] .stage.fs .fsbar{grid-template-columns:minmax(0,1fr) auto}.fsbar.ls .fsm{display:flex}
.sync{display:grid;grid-template-columns:1fr 80px 1fr;gap:8px;align-items:center}
.sync .btn{width:100%}
.sync b{text-align:center;font-size:18px;font-variant-numeric:tabular-nums}
.toast{position:fixed;z-index:40;left:50%;bottom:calc(80px + env(safe-area-inset-bottom));transform:translate(-50%,8px);max-width:min(92vw,520px);padding:11px 16px;border-radius:14px;background:var(--inv);color:var(--inv-ink);font-size:13px;font-weight:600;text-align:center;opacity:0;pointer-events:none;transition:opacity .2s,transform .2s;box-shadow:0 8px 24px rgba(0,0,0,.25)}
.toast.show{opacity:1;transform:translate(-50%,0)}
/* ---------- 넓은 화면 */
@media (min-width:720px){
 :root{--pad:24px}
 .fx-grid{grid-template-columns:1fr 1fr;align-items:stretch}
 .hit{grid-template-columns:160px minmax(0,1fr) auto}
 .qi{grid-template-columns:44px 120px minmax(0,1fr) 40px}
}
@media (min-width:1024px){
 main{display:grid;grid-template-columns:420px minmax(0,1fr);gap:24px;align-items:start;padding:24px}
 .hdr-in{padding:0 20px 0 24px}
 .left{position:sticky;top:80px}
 #v-now{display:flex}
 .tabs{position:static;display:inline-grid;grid-template-columns:repeat(3,auto);height:auto;gap:4px;padding:4px;margin-bottom:16px;border:0;border-radius:14px;background:var(--surface2);backdrop-filter:none;-webkit-backdrop-filter:none}
 .tabs button{flex-direction:row;gap:8px;height:40px;padding:0 18px;border-radius:10px;font-size:14px;color:var(--dim)}
 .tabs button svg{width:18px;height:18px}
 .tabs button.sel{background:var(--surface);color:var(--text);box-shadow:0 1px 3px rgba(0,0,0,.16)}
 [data-theme=dark] .tabs button.sel{background:var(--surface3)}
 .tabs .t-now{display:none}
 .toast{bottom:28px}
}
@media (max-width:1023px){.left{display:contents}}
@media (max-width:420px){:root{--pad:16px}.hit{grid-template-columns:112px minmax(0,1fr)}.hit .acts{grid-column:1/-1;grid-template-columns:1fr 1fr;width:auto}.qi{grid-template-columns:40px minmax(0,1fr) 36px;gap:12px}.qi .th{display:none}.qplay{width:40px;height:40px}.sl{grid-template-columns:76px minmax(0,1fr) 60px;gap:10px}}
@media (max-width:420px){[data-role="1"] .qi{grid-template-columns:40px minmax(0,1fr)}[data-role="0"] .qi{grid-template-columns:64px minmax(0,1fr)}[data-role="0"] .qi .th{display:block;width:64px}[data-role="0"] .hit .acts{grid-template-columns:1fr}}
@media (min-width:1024px){.tabs.one{display:none}}
@media (prefers-reduced-motion:reduce){*{transition:none!important;animation:none!important}}
</style>
</head>
<body>
<header><div class="hdr-in">
 <div class="brand"><svg viewBox="0 0 256 256" width="28" height="28" aria-hidden="true"><rect width="256" height="256" rx="58" fill="#0B0B0D"/><rect x="48" y="106" width="160" height="30" rx="15" fill="#fff" fill-opacity=".3"/><rect x="48" y="106" width="94" height="30" rx="15" fill="#3B8BFF"/><rect x="88" y="160" width="120" height="30" rx="15" fill="#fff" fill-opacity=".3"/><circle cx="131" cy="78" r="12" fill="#3B8BFF"/></svg><span>KaraEnv</span><small id="ver"></small></div>
 <div class="hdr-r"><span class="pill role" id="roleP" style="display:none"></span><span class="pill" id="conn"><i></i><span id="connT"></span></span><button class="ibtn" id="themeBtn" aria-label="theme"></button></div>
</div></header>
<div id="banner" role="status"></div>
<main>
 <div class="left"><section class="view sel" id="v-now" aria-label="now"></section></div>
 <div class="right">
  <nav class="tabs" id="tabs" aria-label="tabs"></nav>
  <section class="view" id="v-queue"></section>
  <section class="view" id="v-fx"></section>
  <section class="view" id="v-screen"></section>
 </div>
</main>
<div class="toast" id="toast" role="status"></div>
<script>
"use strict";
// 접속 코드는 첫 접속에만 주소로 오고, PC 가 쿠키(세션 · 기기 번호)를 줌 → 주소창·기록에 남지 않게 지움
if(new URLSearchParams(location.search).has("k"))try{history.replaceState(null,"",location.pathname)}catch(e){}
try{localStorage.removeItem("karaenv.remote.dev")}catch(e){}
let authLost=false;
const $=s=>document.querySelector(s);
const esc=s=>String(s==null?"":s).replace(/[&<>"']/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"}[c]));
let ROLE=0;   // 0 게스트 · 1 일반 · 2 관리자 (PC 가 정함, 처음엔 게스트)
let mySep=1;try{const v=localStorage.getItem("karaenv.remote.sep");if(v!==null)mySep=Math.max(0,Math.min(2,+v||0))}catch(e){}
document.documentElement.dataset.role="0";
let S=null,P=null,ws=null,wsFails=0,poll=null,tab="now",slowRaw="",dragging=null,lastToast="",toastT=0,openMenu=null,online=false;
const U=k=>(S&&S.ui&&S.ui[k])||({now:"재생",queue:"예약 목록",fx:"보컬",screen:"화면",conn:"PC에 연결하는 중…",lost:"PC와 연결이 끊겼어요 · 다시 연결하는 중"}[k]||"");
const SV='viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"';
const IC={
 play:'<svg viewBox="0 0 24 24" fill="currentColor"><path d="M8 5.6v12.8c0 .8.9 1.3 1.6.9l10.2-6.4c.6-.4.6-1.4 0-1.8L9.6 4.7C8.9 4.3 8 4.8 8 5.6z"/></svg>',
 pause:'<svg viewBox="0 0 24 24" fill="currentColor"><rect x="6.5" y="5" width="4" height="14" rx="1.2"/><rect x="13.5" y="5" width="4" height="14" rx="1.2"/></svg>',
 prev:'<svg viewBox="0 0 24 24" fill="currentColor"><rect x="5" y="5.5" width="2.4" height="13" rx="1"/><path d="M19 6.4v11.2c0 .8-.9 1.2-1.5.8L9.4 13c-.6-.4-.6-1.4 0-1.8l8.1-5.6c.6-.4 1.5 0 1.5.8z"/></svg>',
 next:'<svg viewBox="0 0 24 24" fill="currentColor"><rect x="16.6" y="5.5" width="2.4" height="13" rx="1"/><path d="M5 6.4v11.2c0 .8.9 1.2 1.5.8l8.1-5.6c.6-.4.6-1.4 0-1.8L6.5 5.6C5.9 5.2 5 5.6 5 6.4z"/></svg>',
 back:`<svg ${SV}><path d="M11 7l-5 5 5 5M18 7l-5 5 5 5"/></svg>`,
 fwd:`<svg ${SV}><path d="M6 7l5 5-5 5M13 7l5 5-5 5"/></svg>`,
 stop:'<svg viewBox="0 0 24 24" fill="currentColor"><rect x="6.5" y="6.5" width="11" height="11" rx="2.2"/></svg>',
 jump:`<svg ${SV}><path d="M4 12h11M11 7l5 5-5 5M20 6v12"/></svg>`,
 rec:'<svg viewBox="0 0 24 24" fill="currentColor"><circle cx="12" cy="12" r="6"/></svg>',
 minus:`<svg ${SV} stroke-width="2.2"><path d="M6 12h12"/></svg>`,
 plus:`<svg ${SV} stroke-width="2.2"><path d="M6 12h12M12 6v12"/></svg>`,
 check:`<svg ${SV} stroke-width="2.6"><path d="M5.5 12.5l4 4 9-9.5"/></svg>`,
 up:`<svg ${SV}><path d="M7 14l5-5 5 5"/></svg>`,
 down:`<svg ${SV}><path d="M7 10l5 5 5-5"/></svg>`,
 trash:`<svg ${SV}><path d="M5 7h14M10 7V5h4v2M7 7l1 12h8l1-12"/></svg>`,
 dots:'<svg viewBox="0 0 24 24" fill="currentColor"><circle cx="5.5" cy="12" r="1.7"/><circle cx="12" cy="12" r="1.7"/><circle cx="18.5" cy="12" r="1.7"/></svg>',
 x:`<svg ${SV}><path d="M7 7l10 10M17 7L7 17"/></svg>`,
 spk:`<svg ${SV}><path d="M4 9.5h3.5L12 5.5v13l-4.5-4H4z" fill="currentColor" stroke="none"/><path d="M15.5 9a4 4 0 010 6M18 6.5a7.5 7.5 0 010 11"/></svg>`,
 spkOff:`<svg ${SV}><path d="M4 9.5h3.5L12 5.5v13l-4.5-4H4z" fill="currentColor" stroke="none"/><path d="M16 9.5l5 5M21 9.5l-5 5"/></svg>`,
 headph:`<svg ${SV}><path d="M4 15v-3a8 8 0 0116 0v3"/><rect x="3.5" y="14" width="4" height="6.5" rx="1.6"/><rect x="16.5" y="14" width="4" height="6.5" rx="1.6"/></svg>`,
 shield:`<svg ${SV}><path d="M12 3.5l7 2.6v5.3c0 4.3-2.9 7.9-7 9.1-4.1-1.2-7-4.8-7-9.1V6.1z"/></svg>`,
 user:`<svg ${SV}><circle cx="12" cy="8.5" r="3.6"/><path d="M5 20c.8-3.6 3.6-5.6 7-5.6s6.2 2 7 5.6"/></svg>`,
 info:`<svg ${SV}><circle cx="12" cy="12" r="8.5"/><path d="M12 11v5.5M12 7.6v.2"/></svg>`,
 full:`<svg ${SV}><path d="M4 9V5.5A1.5 1.5 0 015.5 4H9M15 4h3.5A1.5 1.5 0 0120 5.5V9M20 15v3.5a1.5 1.5 0 01-1.5 1.5H15M9 20H5.5A1.5 1.5 0 014 18.5V15"/></svg>`,
 unfull:`<svg ${SV}><path d="M9 4v3.5A1.5 1.5 0 017.5 9H4M20 9h-3.5A1.5 1.5 0 0115 7.5V4M15 20v-3.5a1.5 1.5 0 011.5-1.5H20M4 15h3.5A1.5 1.5 0 019 16.5V20"/></svg>`,
 search:`<svg ${SV}><circle cx="11" cy="11" r="6"/><path d="M20 20l-4.2-4.2"/></svg>`,
 now:`<svg ${SV}><rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5.5 11a6.5 6.5 0 0013 0M12 17.5V21"/></svg>`,
 queue:`<svg ${SV}><path d="M4 6h16M4 12h16M4 18h9"/><path d="M17 15.5v5l4-2.5z" fill="currentColor"/></svg>`,
 fx:`<svg ${SV}><path d="M6 4v16M12 4v16M18 4v16"/><circle cx="6" cy="9" r="2.2" fill="currentColor"/><circle cx="12" cy="15" r="2.2" fill="currentColor"/><circle cx="18" cy="8" r="2.2" fill="currentColor"/></svg>`,
 screen:`<svg ${SV}><rect x="3" y="4.5" width="18" height="12" rx="2.5"/><path d="M9 20h6M12 16.5V20"/></svg>`,
 sun:`<svg ${SV}><circle cx="12" cy="12" r="4"/><path d="M12 2.5v2M12 19.5v2M4.6 4.6l1.4 1.4M18 18l1.4 1.4M2.5 12h2M19.5 12h2M4.6 19.4L6 18M18 6l1.4-1.4"/></svg>`,
 moon:`<svg ${SV}><path d="M20 14.5A8 8 0 119.5 4a6.5 6.5 0 0010.5 10.5z"/></svg>`,
 auto:`<svg ${SV}><circle cx="12" cy="12" r="8.5"/><path d="M12 3.5a8.5 8.5 0 010 17z" fill="currentColor"/></svg>`,
 logo:'<svg viewBox="0 0 256 256"><rect x="48" y="106" width="160" height="30" rx="15" fill="#fff" fill-opacity=".3"/><rect x="48" y="106" width="94" height="30" rx="15" fill="#3B8BFF"/><rect x="88" y="160" width="120" height="30" rx="15" fill="#fff" fill-opacity=".3"/><circle cx="131" cy="78" r="12" fill="#3B8BFF"/></svg>'
};
/* ---------- 테마 (이 브라우저에 기억) */
let themePref="system";try{themePref=localStorage.getItem("karaenv.remote.theme")||"system"}catch(e){}
const mqDark=matchMedia("(prefers-color-scheme: dark)");
function applyTheme(){
 const t=themePref==="system"?(mqDark.matches?"dark":"light"):themePref;
 document.documentElement.dataset.theme=t;
 document.querySelector('meta[name=theme-color]').content=t==="dark"?"#0C0C0E":"#F2F2F6";
 const b=$("#themeBtn");b.innerHTML=themePref==="system"?IC.auto:themePref==="dark"?IC.moon:IC.sun;
 b.setAttribute("aria-label",U("rtheme")||"theme");b.title=(U("rtheme")?U("rtheme")+" · ":"")+(themePref==="system"?U("rt0"):themePref==="dark"?U("rt1"):U("rt2"));
}
function setTheme(p){themePref=p;try{localStorage.setItem("karaenv.remote.theme",p)}catch(e){}applyTheme();if(S)renderScreen()}
mqDark.addEventListener("change",applyTheme);applyTheme();
/* ---------- 보내기 */
function send(cmd){
 if(ROLE<2&&(cmd.c==="add"||cmd.c==="yadd"||cmd.c==="yplay"||cmd.c==="pladd"))cmd=Object.assign({},cmd,{s:mySep});   // 곡마다 고른 보컬 분리
 const q=Object.entries(cmd).map(([k,v])=>k+"="+encodeURIComponent(v)).join("&");
 if(ws&&ws.readyState===1)ws.send(q);
 else fetch("/api/cmd",{method:"POST",headers:{"Content-Type":"application/x-www-form-urlencoded"},body:q}).catch(()=>{});
}
const thr={};
function sendT(key,cmd,ms){const t=Date.now(),o=thr[key];if(o&&t-o.t<ms){clearTimeout(o.h);o.h=setTimeout(()=>{o.t=Date.now();send(cmd)},ms);return}thr[key]={t,h:0};send(cmd)}
function hello(){
 const plat=(navigator.userAgentData&&navigator.userAgentData.platform)||navigator.platform||"";
 let tz="";try{tz=Intl.DateTimeFormat().resolvedOptions().timeZone||""}catch(e){}
 send({c:"hello",scr:screen.width+"x"+screen.height,dpr:Math.round((devicePixelRatio||1)*100)/100,lang:navigator.language||"",tz,touch:("ontouchstart" in window||navigator.maxTouchPoints>0)?1:0,plat});
}
/* ---------- 연결: WebSocket, 안 되면 HTTP */
function toastMsg(m){const tt=$("#toast");if(!tt)return;tt.textContent=m;tt.classList.add("show");clearTimeout(toastT);toastT=setTimeout(()=>tt.classList.remove("show"),2400)}
function connState(on){
 online=on;$("#conn").classList.toggle("on",on);
 $("#connT").textContent=on?U("connected"):U("offline");
 const b=$("#banner");b.style.display=on?"none":"block";
 b.textContent=on?"":authLost?((S&&U("reauth"))||"접속 코드가 바뀌었어요. PC의 QR 코드를 다시 찍어 주세요."):(S?U("lost"):U("conn"));
}
function connect(){
 try{ws=new WebSocket((location.protocol==="https:"?"wss://":"ws://")+location.host+"/ws")}catch(e){fallback();return}
 ws.onopen=()=>{wsFails=0;connState(true);hello()};
 ws.onmessage=e=>{let m;try{m=JSON.parse(e.data)}catch(x){return}if(m.t==="s")onSlow(m.d,e.data);else if(m.t==="p")onFast(m.d);else if(m.t==="r")setRole(m.r)};
 ws.onclose=()=>{connState(false);ws=null;if(++wsFails>=3&&!poll)fallback();else setTimeout(connect,1500)};
}
function fallback(){
 if(poll)return;hello();
 poll=setInterval(()=>fetch("/api/state").then(r=>{if(r.status===403){authLost=true;throw 0}return r.json()}).then(j=>{connState(true);if(j.r!=null)setRole(j.r);onSlow(j.s,JSON.stringify(j.s));onFast(j.p)}).catch(()=>connState(false)),400);
}
/* ---------- 탭 */
const ALLTABS=["now","queue","fx","screen"];
const tabsFor=()=>ROLE>=2?ALLTABS:["now","queue"];
const wide=()=>matchMedia("(min-width:1024px)").matches;
function renderTabs(){
 const T=tabsFor(),vis=wide()?T.filter(t=>t!=="now"):T,el=$("#tabs");
 el.style.gridTemplateColumns=`repeat(${vis.length},${wide()?"auto":"1fr"})`;
 el.classList.toggle("one",vis.length<2);
 el.innerHTML=vis.map(t=>`<button data-tab="${t}" class="t-${t}${t===tab?" sel":""}"${t===tab?' aria-current="page"':""}>${IC[t]}<span>${esc(U(t))}</span></button>`).join("");
}
function setTab(t){
 if(!tabsFor().includes(t))t=ROLE===0?"queue":"now";
 if(wide()&&t==="now")t="queue";
 tab=t;
 for(const v of document.querySelectorAll(".view"))v.classList.toggle("sel",v.id==="v-"+t||(v.id==="v-now"&&wide()));
 renderTabs();
}
matchMedia("(min-width:1024px)").addEventListener("change",()=>setTab(tab));
const ROLEKEY=["rGuest","rUser","rAdmin"];
function roleBadge(){
 const b=$("#roleP");if(!b||!S){if(b)b.style.display="none";return}
 b.style.display="";b.className="pill role r"+ROLE;b.innerHTML=(ROLE===2?IC.shield:IC.user)+`<span>${esc(U(ROLEKEY[ROLE]))}</span>`;
 b.title=U("roleIs")+" · "+U(ROLEKEY[ROLE]);
}
function setRole(r){
 r=Math.max(0,Math.min(2,r|0));
 if(r<1&&LS.on)lsSet(false);
 const changed=r!==ROLE;ROLE=r;document.documentElement.dataset.role=String(r);
 if(!S)return;
 roleBadge();
 if(changed){setTab(tab);renderNow();renderQueue();renderFx();renderScreen();if(P)onFast(P,true);toastMsg(U("roleIs")+" · "+U(ROLEKEY[r]))}
}
/* ---------- 공통 조각 */
const A=a=>esc(JSON.stringify(a));
const sw=(on,act,label)=>`<button class="sw${on?" on":""}" role="switch" aria-checked="${!!on}" aria-label="${esc(label)}" data-act='${A(act)}' data-tog="1"></button>`;
const seg=(items,cls)=>`<div class="seg${cls?" "+cls:""}" role="group">${items.map(([sel,label,act])=>`<button class="${sel?"sel":""}" aria-pressed="${!!sel}" title="${esc(label)}" data-act='${A(act)}'>${esc(label)}</button>`).join("")}</div>`;
const chips=items=>`<div class="chips">${items.map(([sel,label,act])=>`<button class="chip${sel?" sel":""}" aria-pressed="${!!sel}" title="${esc(label)}" data-act='${A(act)}'>${esc(label)}</button>`).join("")}</div>`;
const card=(title,body,aside,id)=>`<div class="card"${id?` id="${id}"`:""}>${title||aside?`<div class="card-h"><h2>${esc(title||"")}</h2>${aside?`<div class="aside">${aside}</div>`:""}</div>`:""}${body}</div>`;
const tog=(labelHtml,on,act)=>`<div class="row"><div class="lb">${labelHtml}</div>${sw(on,act,labelHtml.replace(/<[^>]+>/g,""))}</div>`;
function fmt(t){t=Math.max(0,Math.floor(t||0));return (t/60|0)+":"+String(t%60).padStart(2,"0")}
const artUrl=(qid,ut,yt)=>ut?`/art?q=${qid}&v=${encodeURIComponent(ut)}`:yt?`https://i.ytimg.com/vi/${encodeURIComponent(yt)}/mqdefault.jpg`:"";
const bgStyle=u=>u?`style="background-image:url('${esc(u)}')"`:"";
const thumb=id=>bgStyle(artUrl(0,"",id));
const pBy=id=>S.params.find(p=>p.id===id);
function valText(p,v){const x=v*p.m;return (p.u==="dB"&&x>0?"+":"")+x.toFixed(p.d)+(p.u?(["%",":1","×"].includes(p.u)?p.u:" "+p.u):"")}
function slider(p,label){
 const f=((p.v-p.lo)/(p.hi-p.lo)*100).toFixed(1),l=label||p.l;
 return `<label class="sl"><span class="n" title="${esc(l)}">${esc(l)}</span><input type="range" min="${p.lo*p.m}" max="${p.hi*p.m}" step="${p.st*p.m}" value="${p.v*p.m}" data-p="${p.id}" data-m="${p.m}" style="--f:${f}%" aria-label="${esc(l)}"><span class="v" data-pv="${p.id}">${valText(p,p.v)}</span></label>`;
}
function rangeRow(label,cmd,v,lo,hi,step,mul,txt){
 const f=((v-lo)/(hi-lo)*100).toFixed(1);
 return `<label class="sl stack"><span class="n">${esc(label)}</span><input type="range" min="${lo*mul}" max="${hi*mul}" step="${step*mul}" value="${Math.round(v*mul)}" data-cmd="${cmd}" data-m="${mul}" style="--f:${f}%" aria-label="${esc(label)}"><span class="v">${txt}</span></label>`;
}
/* ---------- 느린 상태 → 화면 */
function onSlow(d,raw){
 if(raw===slowRaw)return;slowRaw=raw;
 const first=!S;S=d;
 document.documentElement.lang=["ko","en","ja","zh-Hans","zh-Hant"][d.lang]||"ko";
 $("#ver").textContent=d.ver||"";
 if(first||$("#tabs").dataset.lang!==String(d.lang)){$("#tabs").dataset.lang=String(d.lang);setTab(tab);applyTheme();connState(online)}
 roleBadge();
 renderNow();renderQueue();renderFx();renderScreen();
 if(P)onFast(P,true);
}
function renderNow(){
 const d=S,v=$("#v-now");
 if(!$("#nowTop")){
  v.innerHTML=`<div class="card" id="nowTop">
   <div class="np"><div class="art" id="art"></div><div style="min-width:0"><div class="ttl" id="ttl"></div><div class="meta" id="meta"></div></div></div>
   <div class="stage" id="stage" aria-live="off"><div class="fsttl" id="fsT"></div><div class="lytools"><button id="lyS" data-ly="-1">${IC.minus}</button><button id="lyB" data-ly="1">${IC.plus}</button><button id="lyF" data-ly="fs">${IC.full}</button></div><div class="ln" id="lnC"></div><div class="rb" id="lnR"></div><div class="nx" id="lnN"></div><div class="nxr" id="lnNR"></div><div class="grip" id="lyG"><i></i></div><div class="fsbar" id="fsBarW"><button class="pbtn usr" id="fsP" data-act='{"c":"play"}'>${IC.play}</button><button class="fsm" id="fsM" data-act='{"local":"lsmute"}'></button><div class="bar"><i id="fsBar"></i></div><span class="tm" id="fsTm">0:00 / 0:00</span></div></div>
   <div class="prog"><input type="range" id="seek" min="0" max="1000" value="0" aria-label="seek"><div class="times"><span id="tPos">0:00</span><span id="tLen">0:00</span></div></div>
   <div class="transport usr">
    <button class="ibtn" data-act='{"c":"prev"}' aria-label="prev">${IC.prev}</button>
    <button class="ibtn" data-act='{"c":"bar","v":-1}' aria-label="-1">${IC.back}</button>
    <button class="play" id="bPlay" data-act='{"c":"play"}' aria-label="play">${IC.play}</button>
    <button class="ibtn" data-act='{"c":"bar","v":1}' aria-label="+1">${IC.fwd}</button>
    <button class="ibtn" data-act='{"c":"next"}' aria-label="next">${IC.next}</button>
   </div>
   <div class="quick usr"><button class="btn usr" data-act='{"c":"jump"}'>${IC.jump}<span id="jL"></span></button><button class="btn usr" data-act='{"c":"stop"}' aria-label="stop">${IC.stop}</button><button class="btn rec adm" id="bRec" data-act='{"c":"rec"}'>${IC.rec}<span></span></button></div>
   <div class="row mt12 adm" id="guide" style="display:none;justify-content:center;min-height:0;gap:10px"><span class="sub" id="guideQ"></span><button class="btn sm acc" data-act='{"c":"confirm"}' id="guideB"></button></div>
  </div>
  <div class="card usr" id="lsCard"></div>
  <div class="card usr"><div class="steppers">
   <div class="step"><button class="ibtn" data-act='{"c":"key","v":-1}' aria-label="-">${IC.minus}</button><div class="c"><small id="kL"></small><b id="vKey">0</b></div><button class="ibtn" data-act='{"c":"key","v":1}' aria-label="+">${IC.plus}</button></div>
   <div class="step"><button class="ibtn" data-act='{"c":"tempo","v":-0.05}' aria-label="-">${IC.minus}</button><div class="c"><small id="tL"></small><b id="vTempo">100%</b></div><button class="ibtn" data-act='{"c":"tempo","v":0.05}' aria-label="+">${IC.plus}</button></div>
  </div><div class="mt12 adm" id="vols"></div></div>
  <div class="card adm" id="vkCard"></div>
  <div class="role-note" id="roleNote"></div>`;
 }
 const art=$("#art"),au=artUrl(d.qid,d.ut,d.thumb);art.innerHTML=au?"":IC.logo;art.style.backgroundImage=au?`url('${au}')`:"";
 $("#ttl").textContent=d.title||U("noSong");
 const rn=$("#roleNote");rn.style.display=ROLE<2?"flex":"none";rn.innerHTML=ROLE<2?IC.info+`<span>${esc(U(ROLE===0?"guestNote":"userNote"))}</span>`:"";
 $("#seek").disabled=ROLE<1;
 LS.key="";renderListen();
 $("#meta").textContent=[d.keyName,d.bpm>0?Math.round(d.bpm)+" BPM":""].filter(Boolean).join(" · ");
 $("#jL").textContent=U("jump");lyLabels();$("#kL").textContent=U("key");$("#tL").textContent=U("tempo");
 $("#guide").style.display=d.guide?"flex":"none";$("#guideQ").textContent=U("guideQ");$("#guideB").textContent=U("confirm");
 const mr=pBy("mrDb"),vo=pBy("voiceDb");
 if(!(dragging&&$("#vols").contains(dragging)))$("#vols").innerHTML=(mr?slider(mr):"")+(vo?slider(vo):"");
 $("#vkCard").innerHTML=`<div class="rows">${tog(`<b>${esc(U("vk"))}</b>`,d.vk,{c:"vk"})}</div>
  <div class="score mt12"><div><div class="sub">${esc(U("score"))}</div><div class="big" id="sc">0</div></div><div class="meters"><div class="meter"><span>IN</span><div><i id="mIn"></i></div></div><div class="meter o"><span>OUT</span><div><i id="mOut"></i></div></div></div></div>`;
}
function qStatus(q){
 if(q.st===0)return U("wait");
 if(q.st===1)return q.stage||"…";
 if(q.st===3)return U("fail")+(q.err?" · "+q.err:"");
 if(q.sep===2)return q.sstage||"…";
 if(q.sep===4)return q.serr||U("fail");
 return q.url?"YouTube":"";
}
/* ---------- 재생목록 링크: 곡을 골라 예약 (처음엔 모두 선택, 고른 상태는 이 기기에만) */
const PLS={gen:-1,sel:[]};
function plCard(pl){
 if(!pl||!pl.open)return "";
 if(PLS.gen!==pl.gen||PLS.sel.length!==pl.items.length){PLS.gen=pl.gen;PLS.sel=pl.items.map(x=>!!x[4])}
 const total=pl.items.filter(x=>x[4]).length,sel=pl.items.filter((x,i)=>x[4]&&PLS.sel[i]).length;
 let body="";
 if(pl.msg)body+=`<p class="sub" style="margin:0 0 8px">${esc(pl.msg)}</p>`;
 if(pl.busy&&!pl.items.length){
  if(!pl.msg)body+=`<p class="sub" style="margin:0 0 8px">${esc(U("plLoad"))}</p>`;
  for(let i=0;i<5;i++)body+=`<div class="pli"><span class="ck sk"></span><div class="th sk"></div><div><div class="sk" style="height:14px;width:${[78,60,72,54,66][i]}%"></div><div class="sk" style="height:12px;width:34%;margin-top:8px"></div></div></div>`;
 }
 if(pl.items.length){
  body+=`<div class="plbar"><span>${esc(U("plSel").replace("{n}",total).replace("{m}",sel))}</span><button class="btn sm" data-act='{"local":"plall","v":1}'>${esc(U("selAll"))}</button><button class="btn sm" data-act='{"local":"plall","v":0}'>${esc(U("selNone"))}</button></div><div class="pllist">`;
  pl.items.forEach((x,i)=>{
   const [id,t,ch,dur,ok]=x,on=ok&&PLS.sel[i];
   body+=`<button class="pli${ok?"":" na"}" role="checkbox" aria-checked="${on}" ${ok?`data-act='${A({local:"plt",v:i})}'`:"disabled"}><span class="ck${on?" on":""}">${on?IC.check:""}</span><span class="th"><img loading="lazy" decoding="async" alt="" onerror="this.remove()" src="https://i.ytimg.com/vi/${encodeURIComponent(id)}/default.jpg"></span><span class="tx"><span class="t2">${esc(t)}</span><span class="ch">${esc(ok?ch:U("plNA"))}</span></span><span class="du">${dur>0?fmt(dur):""}</span></button>`;
  });
  body+=`</div><button class="btn pri plgo" ${sel?"":"disabled"} data-act='{"local":"pladd"}'>${esc(U("plAdd").replace("{m}",sel))}</button>`;
 }
 return card(U("pl")+(pl.title?" · "+pl.title:""),body,`<button class="ibtn" data-act='{"c":"plclose"}' aria-label="${esc(U("close"))}">${IC.x}</button>`);
}
function renderQueue(){
 const d=S,ys=d.ys;
 if(!$("#addIn")){
  $("#v-queue").innerHTML=`<div class="card"><form class="search" id="addForm" autocomplete="off"><input id="addIn" type="search" enterkeyhint="search" aria-label="search"><button class="btn pri" id="addBtn" type="submit">${IC.search}<span></span></button></form><div id="qopt" class="mt16"></div></div><div id="qres"></div><div id="qlist"></div>`;
 }
 $("#addIn").placeholder=U("search");$("#addBtn span").textContent=U("find");
 $("#qopt").innerHTML=ROLE>=2?`<span class="lbl">${esc(U("sep"))}</span>${seg([0,1,2].map(i=>[d.sepMode===i,U("sep"+i),{c:"sepmode",v:i}]))}<div class="rows mt8">${tog(esc(U("autoNext")),d.auto,{c:"auto"})}</div>`
  :`<span class="lbl">${esc(U("sep"))}</span>${seg([0,1,2].map(i=>[mySep===i,U("sep"+i),{local:"sep",v:i}]))}`;
 let r="";
 if(ys.open){
  let body="";
  if(ys.msg)body+=`<p class="sub" style="margin:0 0 4px">${esc(ys.msg)}</p>`;
  if(ys.busy&&!ys.hits.length)for(let i=0;i<5;i++)body+=`<div class="hit"><div class="th sk"></div><div><div class="sk" style="height:14px;width:${[82,64,74,58,70][i]}%"></div><div class="sk" style="height:12px;width:36%;margin-top:10px"></div></div><div class="acts"><div class="sk" style="height:34px;border-radius:17px"></div><div class="sk" style="height:34px;border-radius:17px"></div></div></div>`;
  ys.hits.forEach((x,i)=>{body+=`<div class="hit"><div class="th" ${thumb(x.id)}>${x.dur>0?`<span class="d">${fmt(x.dur)}</span>`:""}</div><div style="min-width:0"><div class="t2">${esc(x.t)}</div><div class="ch">${esc(x.ch)}</div></div><div class="acts"><button class="btn sm acc usr" data-act='${A({c:"yplay",id:i})}'>${IC.play}<span>${esc(U("playNow"))}</span></button><button class="btn sm${x.added?"":" pri"}" ${x.added?"disabled":""} data-act='${A({c:"yadd",id:i})}'>${esc(x.added?U("reserved"):U("reserve"))}</button></div></div>`});
  r=card(U("results")+(ys.q?" · "+ys.q:""),`<div class="rows">${body}</div>`,`<button class="ibtn" data-act='{"c":"ysclose"}' aria-label="${esc(U("close"))}">${IC.x}</button>`);
 }
 r+=plCard(d.pl);
 $("#qres").innerHTML=r;
 let b="";
 if(!d.q.length)b=`<div class="empty-note">${esc(U("empty"))}</div>`;
 for(const q of d.q){
  const cur=q.id===d.qid,busy=q.st===1||q.sep===2;
  const adm=ROLE>=2;
  let tags=adm?`<button class="tag${q.mv?" on":""}" aria-pressed="${q.mv}" data-act='${A({c:"qmv",id:q.id,v:q.mv?0:1})}'>${esc(U("mv"))}</button>`:q.mv?`<span class="tag on static-tag">${esc(U("mv"))}</span>`:"";
  if(q.sep===3&&!adm)tags+=`<span class="tag static-tag">${esc(q.orig?U("orig"):U("mr"))}</span>`;
  else if(q.sep===3)tags+=`<span class="mini-seg" role="group"><button class="${!q.orig?"sel":""}" aria-pressed="${!q.orig}" data-act='${A({c:"qorig",id:q.id,v:0})}'>${esc(U("mr"))}</button><button class="${q.orig?"sel":""}" aria-pressed="${q.orig}" data-act='${A({c:"qorig",id:q.id,v:1})}'>${esc(U("orig"))}</button></span>`;
  if(q.sep===4&&adm)tags+=`<button class="tag warn" data-act='${A({c:"qretry",id:q.id})}'>${esc(U("retry"))}</button>`;
  b+=`<div class="qi${cur?" cur":""}">
   <button class="qplay usr" ${q.st!==2?"disabled":""} data-act='${A({c:"qplay",id:q.id})}' aria-label="${esc(U("play"))}" title="${esc(U("play"))}">${IC.play}</button>
   <div class="th" ${bgStyle(artUrl(q.id,q.ut,q.yt))}></div>
   <div style="min-width:0"><div class="t2">${esc(q.t)}</div><div class="st">${cur?esc(U("playing"))+" · ":""}${esc(qStatus(q))}</div>${busy?`<div class="bar"><i data-qb="${q.id}" data-kind="${q.st===1?0:1}"></i></div>`:""}<div class="tags">${tags}</div></div>
   <div class="more adm"><button class="ibtn" data-menu="${q.id}" aria-label="more" aria-expanded="${openMenu===q.id}">${IC.dots}</button><div class="menu${openMenu===q.id?" open":""}" data-m="${q.id}">
    <button data-act='${A({c:"qup",id:q.id})}'>${IC.up}${esc(U("order"))} ↑</button><button data-act='${A({c:"qdown",id:q.id})}'>${IC.down}${esc(U("order"))} ↓</button><button class="danger" data-act='${A({c:"qdel",id:q.id})}'>${IC.trash}${esc(U("remove"))}</button></div></div>
  </div>`;
 }
 $("#qlist").innerHTML=card(U("queue"),`<div class="rows">${b}</div>`,`<span class="count">${d.q.length}</span>`);
}
function renderFx(){
 if(dragging&&$("#v-fx").contains(dragging))return;
 const d=S;
 let h=card("",`<div class="rows">${tog(`<b>${esc(U("vk"))}</b>`,d.vk,{c:"vk"})}${tog(esc(U("bypass")),d.bypass,{c:"bypass"})}${tog(esc(U("mute")),d.mute,{c:"mute"})}</div>`);
 h+=card(U("presets"),chips(d.presets.map((n,i)=>[d.curPreset===n,n,{c:"preset",id:i}]))+(d.upresets.length?`<span class="lbl mt16">${esc(U("upresets"))}</span>`+chips(d.upresets.map(n=>[d.curPreset===n,n,{c:"upreset",n}])):""));
 let g="";
 d.cards.forEach((c,ci)=>{
  const ps=d.params.filter(p=>p.c===ci);if(!ps.length)return;
  let body="";
  for(const p of ps){
   if(p.k===1)body+=`<div class="rows">${tog(esc(p.l),p.v>=.5,{c:"p",id:p.id})}</div>`;
   else if(p.k===2)body+=`<div style="margin:2px 0 8px">${seg(p.o.map((n,i)=>[Math.round(p.v)===i,n,{c:"p",id:p.id,v:i}]),p.o.length>3?"wrap":"")}</div>`;
   else body+=slider(p);
  }
  g+=card(c.t,body,c.on===null?"":sw(c.on,{c:"card",id:ci},c.t));
 });
 $("#v-fx").innerHTML=h+`<div class="fx-grid">${g}</div>`;
}
function renderScreen(){
 if(dragging&&$("#v-screen").contains(dragging))return;
 const d=S,lyrOn=d.tj?d.tjLyr:d.kLyr;
 let h=card("",`<div class="rows">${tog(`<b>${esc(U("tj"))}</b>`,d.tj,{c:"tj"})}${tog(esc(U("lyr")),lyrOn,{c:"lyr"})}${tog(esc(U("furiL")),d.furi,{c:"furi"})}${tog(esc(U("rubyL")),d.ruby,{c:"ruby"})}${tog(esc(U("live")),d.live,{c:"live"})}${tog(esc(U("graph")),d.graph,{c:"graph"})}${tog(esc(U("kvideo")),d.kVideo,{c:"kvideo"})}</div>`);
 h+=card(U("bg"),chips(d.bgs.map(b=>[d.bg===b[0],b[1],{c:"bg",v:b[0]}])));
 h+=card(U("sync"),`<div class="sync"><button class="btn" data-act='{"c":"lyoff","v":-0.1}'>−0.1</button><b id="offV">${(d.off>0?"+":"")+d.off.toFixed(1)}</b><button class="btn" data-act='{"c":"lyoff","v":0.1}'>+0.1</button></div>
  <button class="btn acc mt12" style="width:100%" data-act='{"c":"tap"}'>${esc(U("tap"))}</button>
  ${d.lstat?`<p class="sub" style="margin:12px 0 4px">${esc(d.lstat)}</p>`:""}
  <div class="mt8">${rangeRow(U("lsize"),"lscale",d.lscale,.6,1.6,.05,100,Math.round(d.lscale*100)+"%")}${rangeRow(U("big"),"big",d.big,1,1.5,.05,100,"×"+d.big.toFixed(2))}</div>`);
 h+=card(U("display"),`<span class="lbl">${esc(U("style"))}</span>${seg([0,1,2,3].map(i=>[d.style===i,U("st"+i),{c:"style",v:i}]),"wrap")}
  <span class="lbl mt16">${esc(U("smode"))}</span>${seg([0,1,2].map(i=>[d.smode===i,U("sm"+i),{c:"smode",v:i}]))}
  <span class="lbl mt16">${esc(U("appTheme"))}</span>${seg([0,1,2].map(i=>[d.theme===i,U("t"+i),{c:"theme",v:i}]))}
  <span class="lbl mt16">${esc(U("rtheme"))}</span>${seg([["system",U("rt0")],["dark",U("rt1")],["light",U("rt2")]].map(([k,l])=>[themePref===k,l,{local:"theme",v:k}]))}`);
 $("#v-screen").innerHTML=h;
}
/* ---------- 빠른 상태 + 시계 (보간) */
const clk={pos:0,t:0,rate:0,len:0};
const LAT=0.06;   // 서버에서 여기까지 오는 평균 지연 (초)
function nowPos(){const p=clk.pos+(performance.now()/1000-clk.t)*clk.rate;return clk.len>0?Math.min(clk.len,p):p}
function onFast(p,re){
 P=p;if(!S)return;
 if(!re){
  const t=performance.now()/1000,rate=p.pl?p.tempo:0,sample=p.pos+(p.pl?LAT*p.tempo:0),pred=nowPos(),err=sample-pred;
  if(rate!==clk.rate||Math.abs(err)>0.35||!clk.t){clk.pos=sample;clk.t=t}
  else{clk.pos=pred+err*0.2;clk.t=t}   // 조금씩 맞춤 (튀지 않게)
  clk.rate=rate;clk.len=p.len;
 }
 const bp=$("#bPlay");if(bp){const w=p.pl?"pause":"play";if(bp.dataset.ic!==w){bp.dataset.ic=w;bp.innerHTML=IC[w]}}
 const kv=$("#vKey");if(kv){kv.textContent=(p.key>0?"+":"")+p.key;$("#vTempo").textContent=Math.round(p.tempo*100)+"%"}
 const sc=$("#sc");if(sc)sc.textContent=p.sc;
 const mi=$("#mIn");if(mi){mi.style.width=Math.min(100,p.inPk*100)+"%";$("#mOut").style.width=Math.min(100,p.outPk*100)+"%"}
 const br=$("#bRec");if(br){br.classList.toggle("on",p.rec);br.querySelector("span").textContent=p.rec?fmt(p.recs):U("rec")}
 if(p.qp)for(const [id,a,b] of p.qp){const e=document.querySelector(`[data-qb="${id}"]`);if(e)e.style.width=((e.dataset.kind==="0"?a:b)*100).toFixed(1)+"%"}
 if(p.toast&&p.toast!==lastToast)toastMsg(p.toast);
 lastToast=p.toast;
}
/* ---------- 싱크 가사 (프로그램과 같은 계산: 단어 시각 → 부른 글자 수) */
const ly={key:"",spans:[],line:null,info:null,last:-1};
function lineChars(L){   // 화면 글자 (앞 공백 뺌) + 단어별 [시작, 끝, 글자 수]
 if(!L.w||!L.w.length){const s=(L.x||"").replace(/^\s+/,"");return {text:s,words:[]}}
 let text="",lead=true;const words=[];
 for(const w of L.w){let s=w[2];if(lead){s=s.replace(/^\s+/,"");if(s)lead=false}words.push([w[0],w[1],Array.from(s).length]);text+=s}
 return {text,words};
}
function sung(info,L,t){
 if(t<L.t)return 0;
 if(!info.words.length)return Array.from(info.text).length*Math.min(1,(t-L.t)/Math.max(.5,L.e-L.t));
 let n=0;
 for(const [a,b,c] of info.words){
  if(t<a)return n;
  if(t<b)return n+c*Math.min(1,Math.max(0,(t-a)/Math.max(.05,b-a)));
  n+=c;
 }
 return n;
}
function lineModel(L){   // 원문 글자 · 후리가나 · 한글 독음 조각
 const info=lineChars(L),text=(L.m!=null&&L.m!=="")?L.m.replace(/^\s+/,""):info.text;
 return {info,ch:Array.from(text),fu:(L.fu||[]).filter(f=>f[1]>0),sg:L.sg||null,jp:!!L.jp};
}
function mainHtml(M){
 let h="",k=0,fi=0;const fu=M.fu;
 while(k<M.ch.length){
  while(fi<fu.length&&fu[fi][0]<k)fi++;
  const f=fu[fi];
  if(f&&f[0]===k){
   h+=`<ruby>${M.ch.slice(k,k+f[1]).map(c=>`<span>${esc(c)}</span>`).join("")}<rt>${Array.from(f[2]).map(c=>`<span>${esc(c)}</span>`).join("")}</rt></ruby>`;
   k+=f[1];fi++;continue;
  }
  h+=`<span>${esc(M.ch[k])}</span>`;k++;
 }
 return h;
}
function rubyParts(M){   // 아래 줄: 조각마다 [원문 시작, 원문 글자 수, 앞 띄어쓰기, 독음 글자들]
 if(!M.sg)return [];
 const out=[];let a=0,first=true;
 for(const [n,r,glue] of M.sg){
  if(r){out.push([a,n,!first&&!glue,Array.from(r)]);first=false}
  a+=n;
 }
 return out;
}
function fitLine(el,minK){   // 한 줄에 들어가게 글자를 줄임 (프로그램처럼) · 너무 작아지면 줄바꿈
 if(!el)return;el.style.removeProperty("--fit");
 const st=$("#stage");if(!st||!el.textContent)return;
 const cs=getComputedStyle(st),avail=st.clientWidth-parseFloat(cs.paddingLeft)-parseFloat(cs.paddingRight)-2;
 el.style.whiteSpace="nowrap";const w=el.scrollWidth;el.style.whiteSpace="";
 if(w>avail&&avail>0)el.style.setProperty("--fit",Math.max(minK,avail/w).toFixed(3));
}
function fitAll(){fitLine($("#lnC"),.62);fitLine($("#lnR"),.7);fitLine($("#lnN"),.62);fitLine($("#lnNR"),.7)}
function drawLyrics(){
 const st=$("#stage");if(!st||!P)return;
 const lyd=P.ly,lines=(lyd&&lyd.lines)||[],t=nowPos()-((lyd&&lyd.off)||0);
 const C=$("#lnC"),R=$("#lnR"),N=$("#lnN");
 if(!lyd||!lyd.on||!lines.length){if(ly.key!=="none"){ly.key="none";C.className="ln";C.innerHTML=`<span class="empty" style="color:#7F8AB0">${esc(P.ld?U("noLyr"):"")}</span>`;R.textContent="";N.textContent="";N.className="nx";$("#lnNR").textContent="";st.classList.remove("tri");ly.spans=[];ly.groups=[];ly.rb=[]}return}
 let i=-1;for(let k=0;k<lines.length;k++)if(lines[k].t<=t)i=k;
 let cur,nxt;
 if(i<0){cur=lines[0];nxt=lines[1]}
 else if(t>lines[i].e+0.3&&lines[i+1]){cur=lines[i+1];nxt=lines[i+2]}   // 간주 중에는 다음 줄을 미리
 else{cur=lines[i];nxt=lines[i+1]}
 const key=cur.t+"|"+(cur.w?cur.w.length:0)+"|"+(cur.m||cur.x||"")+"|"+JSON.stringify(cur.fu||0)+"|"+JSON.stringify(cur.sg||0)+"|"+(nxt?nxt.t+JSON.stringify(nxt.fu||0):"");
 if(key!==ly.key){
  const swap=ly.key&&ly.key!=="none"&&(!ly.line||ly.line.t!==cur.t);ly.key=key;ly.line=cur;const M=lineModel(cur);ly.info=M.info;ly.last=-1;
  C.innerHTML=mainHtml(M);C.className="ln"+(M.fu.length?" hasfu":"");if(M.jp)C.setAttribute("lang","ja");else C.removeAttribute("lang");
  ly.spans=Array.from(C.querySelectorAll(":scope > span, :scope > ruby > span"));
  ly.groups=Array.from(C.querySelectorAll("ruby")).map((r,j)=>[M.fu[j][0],M.fu[j][1],Array.from(r.querySelectorAll("rt span"))]);
  const parts=rubyParts(M);
  R.innerHTML=parts.map(([a,n,sp,cs])=>(sp?"<span> </span>":"")+cs.map(c=>`<span>${esc(c)}</span>`).join("")).join("");
  ly.rb=[];{let q=0;const kids=Array.from(R.children);for(const [a,n,sp,cs] of parts){const sps=sp?kids[q++]:null;ly.rb.push([a,n,sps,kids.slice(q,q+cs.length)]);q+=cs.length}}
  const NR=$("#lnNR");
  if(nxt){const NM=lineModel(nxt);N.innerHTML=mainHtml(NM).replace(/<\/?span>/g,"");N.className="nx"+(NM.fu.length?" hasfu":"");if(NM.jp)N.setAttribute("lang","ja");else N.removeAttribute("lang");
   NR.textContent=rubyParts(NM).map(([a,n,sp,cs])=>(sp?" ":"")+cs.join("")).join("")}   // 다음 줄 한글 독음
  else{N.innerHTML="";N.className="nx";NR.textContent=""}
  st.classList.toggle("tri",!!(M.fu.length||parts.length));
  lyApply(false);fitAll();
  if(swap){st.classList.add("swap");requestAnimationFrame(()=>requestAnimationFrame(()=>st.classList.remove("swap")))}
 }
 const n=sung(ly.info,ly.line,t);
 if(Math.abs(n-ly.last)<0.002)return;ly.last=n;
 const setF=(el,f)=>{const v=f<=0?"0%":f>=1?"100%":(f*100).toFixed(1)+"%";if(el.style.getPropertyValue("--f")!==v)el.style.setProperty("--f",v)};
 const cl=x=>Math.max(0,Math.min(1,x));
 ly.spans.forEach((s,k)=>setF(s,cl(n-k)));
 for(const [a,len,ks] of ly.groups){const p=cl((n-a)/len)*ks.length;ks.forEach((s,j)=>setF(s,cl(p-j)))}   // 후리가나: 한자 범위와 같이
 for(const [a,len,sp,ks] of ly.rb){const fr=cl((n-a)/Math.max(1,len));if(sp)setF(sp,fr>0?1:0);const p=fr*ks.length;ks.forEach((s,j)=>setF(s,cl(p-j)))}   // 한글 독음: 문절 단위
}
/* ---------- 이 기기에서 듣기 (일반 권한 이상): PC 가 트는 곡 파일을 받아 PC 시계에 맞춰 틂 */
const SILENT="data:audio/wav;base64,UklGRigAAABXQVZFZm10IBAAAAABAAEARKwAAIhYAQACABAAZGF0YQQAAAAAAAAA";
const LS={on:false,muted:true,src:"",audio:null,off:0,blocked:false,lastSeek:0,err:false,key:"",vol:1,ctx:null,gain:null};
try{LS.off=+localStorage.getItem("karaenv.remote.lsoff")||0;const v=localStorage.getItem("karaenv.remote.lsvol");if(v!==null)LS.vol=Math.max(0,Math.min(1,+v))}catch(e){}
// 음량: iPhone 은 audio.volume 을 바꿀 수 없어 Web Audio 의 게인으로 (안 되면 audio.volume)
function lsGraph(a){
 if(LS.ctx||LS.noCtx)return;
 try{const C=window.AudioContext||window.webkitAudioContext;LS.ctx=new C();LS.gain=LS.ctx.createGain();LS.ctx.createMediaElementSource(a).connect(LS.gain);LS.gain.connect(LS.ctx.destination)}
 catch(e){LS.ctx=null;LS.gain=null;LS.noCtx=true}
}
function lsApplyVol(){
 const a=LS.audio;if(!a)return;
 if(LS.gain){LS.gain.gain.value=LS.vol;if(a.volume!==1)a.volume=1}else{try{a.volume=LS.vol}catch(e){}}
}
function lsSetVol(v,save){LS.vol=Math.max(0,Math.min(1,v));lsApplyVol();if(save)try{localStorage.setItem("karaenv.remote.lsvol",LS.vol)}catch(e){}}
function lsAudio(){
 if(LS.audio)return LS.audio;
 const a=new Audio();a.preload="auto";a.setAttribute("playsinline","");a.muted=true;
 try{a.preservesPitch=true;a.webkitPreservesPitch=true}catch(e){}
 a.addEventListener("error",()=>{if(LS.src&&a.getAttribute("src")===LS.src){LS.err=true;LS.full=false;renderListen();
  fetch(LS.src,{method:"HEAD",cache:"no-store"}).then(r=>{if(r.status===503){LS.full=true;LS.key="";renderListen();setTimeout(()=>{if(LS.on&&LS.full){LS.err=false;LS.full=false;LS.src=""}},15000)}}).catch(()=>{})}});
 ["progress","loadedmetadata","canplay","playing","waiting"].forEach(ev=>a.addEventListener(ev,()=>renderListen()));
 return LS.audio=a;
}
const lsUrl=()=>S&&S.au&&!S.auBad&&S.qid>0?`/audio?q=${S.qid}&v=${encodeURIComponent(S.au)}`:"";
function lsSet(on){   // 누를 때(사용자 동작 안)에 불러야 휴대폰 브라우저가 소리를 허락함
 const a=lsAudio();
 LS.on=on&&ROLE>=1;LS.err=false;LS.blocked=false;
 if(LS.on){
  LS.muted=false;a.muted=false;
  lsGraph(a);if(LS.ctx&&LS.ctx.state!=="running")LS.ctx.resume().catch(()=>{});   // 누를 때 켜야 휴대폰이 소리를 허락함
  lsApplyVol();
  const u=lsUrl();LS.src=u;a.src=u||SILENT;
  const pr=a.play();if(pr&&pr.then)pr.then(()=>{if(!u||!(P&&P.pl))a.pause()}).catch(()=>{LS.blocked=true;renderListen()});
 }else{
  LS.muted=true;a.muted=true;a.pause();a.removeAttribute("src");try{a.load()}catch(e){}LS.src="";
 }
 LS.key="";renderListen();
}
function lsMute(m){const a=lsAudio();LS.muted=m;a.muted=m;LS.key="";renderListen()}
function lsResume(){const a=lsAudio();LS.blocked=false;if(LS.ctx&&LS.ctx.state!=="running")LS.ctx.resume().catch(()=>{});const pr=a.play();if(pr&&pr.catch)pr.catch(()=>{LS.blocked=true;renderListen()});LS.key="";renderListen()}
function lsTick(){
 const a=LS.audio;
 if(!LS.on||!a||!S||!P)return;
 if(document.hidden){if(!a.paused)a.pause();return}   // 화면을 벗어나면 멈춤 (PC 와 어긋나지 않게)
 const u=lsUrl();
 if(u!==LS.src){LS.src=u;LS.err=false;if(u){a.src=u;try{a.load()}catch(e){}}else{a.pause();a.removeAttribute("src");try{a.load()}catch(e){}}renderListen()}
 if(!u||LS.err)return;
 a.muted=LS.muted;
 const target=Math.max(0,nowPos()+LS.off),playing=!!(P.pl&&P.ld);
 if(a.readyState<1)return;   // 아직 길이도 모름
 const err=a.currentTime-target,now=performance.now();
 if(!playing){
  if(!a.paused)a.pause();
  if(Math.abs(err)>0.25&&now-LS.lastSeek>500){a.currentTime=target;LS.lastSeek=now}
  return;
 }
 if(Math.abs(err)>0.3){   // 많이 어긋남 (탐색 · 곡 처음): 바로 옮김
  if(now-LS.lastSeek>700){a.currentTime=Math.min(target+0.08,(a.duration||1e9)-0.1);LS.lastSeek=now}
 }
 const base=clk.rate>0?clk.rate:1;
 const nudge=Math.abs(err)<0.03?0:Math.max(-0.05,Math.min(0.05,-err*0.6));   // 조금 어긋남: 빠르기를 살짝 바꿔 맞춤
 const rate=Math.round(base*(1+nudge)*1000)/1000;
 if(Math.abs(a.playbackRate-rate)>0.0015)a.playbackRate=rate;
 if(LS.ctx&&LS.ctx.state==="suspended")LS.ctx.resume().catch(()=>{LS.blocked=true;renderListen()});
 if(a.paused&&!LS.blocked){const pr=a.play();if(pr&&pr.catch)pr.catch(()=>{LS.blocked=true;renderListen()})}
}
setInterval(lsTick,100);
document.addEventListener("visibilitychange",()=>{if(!document.hidden)lsTick()});
function lsBuffered(a){
 const d=a.duration;if(!d||!isFinite(d))return 0;
 let e=0;for(let i=0;i<a.buffered.length;i++)if(a.buffered.start(i)<=a.currentTime+1)e=Math.max(e,a.buffered.end(i));
 let tot=0;for(let i=0;i<a.buffered.length;i++)tot+=a.buffered.end(i)-a.buffered.start(i);
 return Math.min(1,tot/d);
}
function renderListen(){
 const c=$("#lsCard");
 const fb=$("#fsBarW"),fm=$("#fsM");
 if(fb)fb.classList.toggle("ls",LS.on&&ROLE>=1);
 if(fm){const v=LS.muted?"m":"u";if(fm.dataset.v!==v){fm.dataset.v=v;fm.innerHTML=LS.muted?IC.spkOff:IC.spk;fm.setAttribute("aria-label",LS.muted?U("lsUnmute"):U("mute"));fm.title=fm.getAttribute("aria-label")}}
 if(!c||!S)return;
 if(dragging&&c.contains(dragging))return;   // 음량을 끄는 중엔 다시 그리지 않음
 const a=LS.audio,u=lsUrl();
 let msg="",sub="",bad=false,pct=-1;
 if(LS.on){
  if(S.auBad){msg=U("lsBad");bad=true}
  else if(!u)msg=U("lsWait");
  else if(LS.err){msg=LS.full?U("lsFull"):U("lsErr");bad=true}
  else if(LS.blocked){msg=U("lsTap")}
  else if(a){
   const b=lsBuffered(a);
   if(a.readyState<3){pct=b;msg=U("lsLoad")+" "+Math.round(b*100)+"%"}   // 틀 만큼 받기 전
   else msg=P&&P.pl?U("playing"):U("lsReady");
  }
  if(P&&P.key)sub=U("lsKey");
 }
 const key=[LS.on,LS.muted,msg,sub,bad,pct<0?-1:Math.round(pct*50),LS.off,LS.blocked].join("|");
 if(key===LS.key)return;LS.key=key;
 let h=`<div class="rows">${tog(`<span style="display:inline-flex;align-items:center;gap:10px">${IC.headph.replace("<svg",'<svg style="width:20px;height:20px;flex:none;color:var(--dim)"')}<b>${esc(U("listen"))}</b></span>`,LS.on,{local:"ls"})}</div>`;
 if(!LS.on)h+=`<p class="sub" style="margin:6px 0 0">${esc(U("lsSub"))}</p>`;
 else{
  h+=`<div class="ls-st"><div class="msg${bad?" bad":""}">${esc(msg)}${sub?`<small>${esc(sub)}</small>`:""}${pct>=0&&pct<0.999?`<div class="ls-bar"><i style="width:${(pct*100).toFixed(1)}%"></i></div>`:""}</div>`;
  h+=LS.blocked?`<button class="btn sm acc" data-act='{"local":"lsplay"}'>${IC.spk}<span>${esc(U("lsTapB"))}</span></button>`
   :`<button class="btn sm mbtn${LS.muted?" on":""}" aria-pressed="${LS.muted}" data-act='{"local":"lsmute"}'>${LS.muted?IC.spkOff:IC.spk}<span>${esc(LS.muted?U("lsUnmute"):U("mute"))}</span></button>`;
  const vp=Math.round(LS.vol*100);
  h+=`</div><label class="sl ls-vol"><span class="n">${esc(U("vol"))}</span><input type="range" min="0" max="100" step="1" value="${vp}" data-lsvol="1" style="--f:${vp}%" aria-label="${esc(U("vol"))}"><span class="v" id="lsVolV">${vp}%</span></label>`;
  h+=`<div class="ls-sync"><span>${esc(U("lsSync"))}</span><button class="ibtn" data-act='{"local":"lsoff","v":-0.05}' aria-label="-0.05">${IC.minus}</button><b>${(LS.off>0?"+":"")+LS.off.toFixed(2)}s</b><button class="ibtn" data-act='{"local":"lsoff","v":0.05}' aria-label="+0.05">${IC.plus}</button></div>`;
 }
 c.innerHTML=h;
}
/* ---------- 가사 창 크기 · 전체 화면 (이 브라우저에 기억) */
const LYH0=172,LYMIN=120,LYMAX=640;
let lyH=LYH0,lyK=1;try{lyH=+localStorage.getItem("karaenv.remote.lyh")||LYH0;lyK=+localStorage.getItem("karaenv.remote.lyk")||1}catch(e){}
function lyMax(){return Math.max(LYMIN,Math.min(LYMAX,Math.round(innerHeight*.8)))}
function lyApply(save){
 const st=$("#stage");if(!st)return;
 lyH=Math.max(LYMIN,Math.min(lyMax(),Math.round(lyH)));lyK=Math.max(.6,Math.min(1.8,Math.round(lyK*100)/100));
 st.style.setProperty("--lyh",lyH+"px");
 if(st.classList.contains("fs"))st.style.setProperty("--lyk",st.classList.contains("tri")?(lyK*.82).toFixed(3):lyK);else st.style.removeProperty("--lyk");
 fitAll();
 if(save)try{localStorage.setItem("karaenv.remote.lyh",lyH);localStorage.setItem("karaenv.remote.lyk",lyK)}catch(e){}
}
let toolsHint=false;
function lyLabels(){
 const fs=isFs();
 if(!toolsHint&&$("#stage")){toolsHint=true;setTimeout(()=>showTools(4000),300)}
 const set=(id,l)=>{const b=$(id);if(b){b.setAttribute("aria-label",l);b.title=l}};
 set("#lyS",U("lySmall"));set("#lyB",U("lyBig"));set("#lyF",fs?U("lyExit"):U("lyFull"));set("#lyG",U("lyGrip"));
 const f=$("#lyF");if(f)f.innerHTML=fs?IC.unfull:IC.full;
 lyApply(false);
}
const isFs=()=>{const st=$("#stage");return !!(st&&st.classList.contains("fs"))};
let wake=null,idleT=0;
function fsIdle(){const st=$("#stage");if(!st)return;st.classList.remove("idle");clearTimeout(idleT);if(isFs())idleT=setTimeout(()=>st.classList.add("idle"),3000)}
function setFs(on){
 const st=$("#stage");if(!st||on===isFs())return;
 st.classList.toggle("fs",on);document.body.classList.toggle("fsmode",on);
 if(on){
  const rq=st.requestFullscreen||st.webkitRequestFullscreen;
  if(rq&&!document.fullscreenElement&&!document.webkitFullscreenElement){try{const r=rq.call(st,{navigationUI:"hide"});if(r&&r.catch)r.catch(()=>{})}catch(e){}}
  try{if(navigator.wakeLock)navigator.wakeLock.request("screen").then(w=>wake=w).catch(()=>{})}catch(e){}
 }else{
  const fe=document.fullscreenElement||document.webkitFullscreenElement;
  if(fe){const ex=document.exitFullscreen||document.webkitExitFullscreen;try{const r=ex.call(document);if(r&&r.catch)r.catch(()=>{})}catch(e){}}
  if(wake){try{wake.release()}catch(e){}wake=null}
 }
 ly.last=-1;lyLabels();fsIdle();
}
function onFsChange(){if(!(document.fullscreenElement||document.webkitFullscreenElement)&&isFs())setFs(false)}
document.addEventListener("fullscreenchange",onFsChange);document.addEventListener("webkitfullscreenchange",onFsChange);
document.addEventListener("click",e=>{
 const b=e.target.closest("[data-ly]");if(!b)return;
 e.stopPropagation();const v=b.dataset.ly;
 if(v==="fs"){setFs(!isFs());return}
 if(isFs())lyK+=(+v)*.1;else lyH+=(+v)*48;
 lyApply(true);
},true);
document.addEventListener("keydown",e=>{if(e.key==="Escape"&&isFs())setFs(false)});
let toolsT=0;
function showTools(ms){const st=$("#stage");if(!st)return;st.classList.add("tools");clearTimeout(toolsT);toolsT=setTimeout(()=>st.classList.remove("tools"),ms||3000)}
document.addEventListener("pointerdown",e=>{if(e.target.closest("#stage")&&!e.target.closest("#lyG"))showTools(e.target.closest("[data-ly]")?4000:3000)},true);
["pointermove","pointerdown","keydown"].forEach(ev=>document.addEventListener(ev,()=>{if(isFs())fsIdle()},{passive:true}));
addEventListener("resize",()=>lyApply(false));
let gripD=null;
document.addEventListener("pointerdown",e=>{
 const g=e.target.closest("#lyG");if(!g)return;
 e.preventDefault();gripD={y:e.clientY,h:lyH,el:g};g.classList.add("on");try{g.setPointerCapture(e.pointerId)}catch(x){}
});
document.addEventListener("pointermove",e=>{if(!gripD)return;lyH=gripD.h+(e.clientY-gripD.y);lyApply(false)});
const gripEnd=()=>{if(!gripD)return;gripD.el.classList.remove("on");gripD=null;lyApply(true)};
document.addEventListener("pointerup",gripEnd);document.addEventListener("pointercancel",gripEnd);
document.addEventListener("dblclick",e=>{if(e.target.closest("#lyG")){lyH=LYH0;lyApply(true)}});
function drawFsBar(pos){
 if(!isFs())return;
 const b=$("#fsBar");if(b)b.style.width=(clk.len>0?Math.min(100,pos/clk.len*100):0).toFixed(2)+"%";
 const tm=$("#fsTm"),s=fmt(pos)+" / "+fmt(clk.len);if(tm&&tm.textContent!==s)tm.textContent=s;
 const tt=$("#fsT"),ti=(S&&S.title)||"";if(tt&&tt.textContent!==ti)tt.textContent=ti;
 const pb=$("#fsP"),pl=!!(P&&P.pl);if(pb&&pb.dataset.pl!==String(pl)){pb.dataset.pl=String(pl);pb.innerHTML=pl?IC.pause:IC.play}
}
function frame(){
 if(P&&S){
  const pos=nowPos(),sk=$("#seek");
  if(sk&&dragging!==sk){const v=clk.len>0?Math.round(pos/clk.len*1000):0;if(+sk.value!==v)sk.value=v;sk.style.setProperty("--f",(clk.len>0?pos/clk.len*100:0).toFixed(2)+"%");
   const a=fmt(pos);if($("#tPos").textContent!==a)$("#tPos").textContent=a;const b=fmt(clk.len);if($("#tLen").textContent!==b)$("#tLen").textContent=b}
  drawLyrics();drawFsBar(pos);
 }
 requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
/* ---------- 입력 */
function closeMenus(){openMenu=null;document.querySelectorAll(".menu.open").forEach(m=>m.classList.remove("open"))}
document.addEventListener("click",e=>{
 const tb=e.target.closest("[data-tab]");if(tb){setTab(tb.dataset.tab);window.scrollTo({top:0,behavior:"smooth"});return}
 if(e.target.closest("#themeBtn")){setTheme(themePref==="system"?"dark":themePref==="dark"?"light":"system");return}
 const mb=e.target.closest("[data-menu]");
 if(mb){const id=+mb.dataset.menu,was=openMenu===id;closeMenus();if(!was){openMenu=id;const m=document.querySelector(`.menu[data-m="${id}"]`);if(m)m.classList.add("open")}return}
 if(openMenu!==null&&!e.target.closest(".menu"))closeMenus();
 const b=e.target.closest("[data-act]");if(!b||b.disabled)return;
 const a=JSON.parse(b.dataset.act);
 if(a.local==="theme"){setTheme(a.v);return}
 if(a.local==="plt"){PLS.sel[a.v]=!PLS.sel[a.v];renderQueue();return}
 if(a.local==="plall"){const pl=S&&S.pl;if(pl)PLS.sel=pl.items.map(x=>!!(x[4]&&+a.v));renderQueue();return}
 if(a.local==="pladd"){const pl=S&&S.pl;if(pl){send({c:"pladd",g:pl.gen,m:pl.items.map((x,i)=>x[4]&&PLS.sel[i]?"1":"0").join("")})}return}
 if(a.local==="ls"){lsSet(!LS.on);return}
 if(a.local==="lsmute"){lsMute(!LS.muted);return}
 if(a.local==="lsplay"){lsResume();return}
 if(a.local==="lsoff"){LS.off=Math.max(-1,Math.min(1,Math.round((LS.off+(+a.v))*100)/100));try{localStorage.setItem("karaenv.remote.lsoff",LS.off)}catch(e){}LS.key="";renderListen();return}
 if(a.local==="sep"){mySep=+a.v;try{localStorage.setItem("karaenv.remote.sep",mySep)}catch(e){}renderQueue();return}
 if(b.dataset.tog){const on=!b.classList.contains("on");b.classList.toggle("on",on);b.setAttribute("aria-checked",on);a.v=on?1:0}
 if(b.closest(".menu"))closeMenus();
 send(a);
});
document.addEventListener("submit",e=>{
 if(e.target.id!=="addForm")return;e.preventDefault();
 const i=$("#addIn"),v=i.value.trim();if(!v)return;
 if(/^(https?:\/\/|www\.|youtu|m\.youtube)/i.test(v)){send({c:"add",u:v});i.value=""}else{send({c:"search",q:v});i.blur()}
});
document.addEventListener("pointerdown",e=>{if(e.target.matches("input[type=range]"))dragging=e.target});
function endDrag(){const d=dragging;dragging=null;if(d&&d.id==="seek"&&clk.len>0){const v=d.value/1000*clk.len;send({c:"seek",v:v.toFixed(2)});clk.pos=v;clk.t=performance.now()/1000}}
document.addEventListener("pointerup",endDrag);document.addEventListener("pointercancel",endDrag);
document.addEventListener("input",e=>{
 const r=e.target;if(!r.matches("input[type=range]"))return;
 r.style.setProperty("--f",((r.value-r.min)/(r.max-r.min)*100).toFixed(1)+"%");
 if(r.id==="seek"){if(clk.len>0)$("#tPos").textContent=fmt(r.value/1000*clk.len);return}
 if(r.dataset.lsvol){lsSetVol(r.value/100,true);const o=$("#lsVolV");if(o)o.textContent=r.value+"%";return}
 const m=parseFloat(r.dataset.m||1),v=parseFloat(r.value)/m;
 if(r.dataset.p){const p=pBy(r.dataset.p);if(p){const o=document.querySelector(`[data-pv="${p.id}"]`);if(o)o.textContent=valText(p,v)}sendT(r.dataset.p,{c:"p",id:r.dataset.p,v:v.toFixed(4)},60)}
 else if(r.dataset.cmd){const o=r.parentElement.querySelector(".v");if(o)o.textContent=r.dataset.cmd==="big"?"×"+v.toFixed(2):Math.round(v*100)+"%";sendT(r.dataset.cmd,{c:r.dataset.cmd,v:v.toFixed(3)},80)}
});
document.addEventListener("keydown",e=>{if(e.key==="Escape"&&openMenu!==null)closeMenus()});
renderTabs();connState(false);connect();
</script>
</body>
</html>)KRP";
