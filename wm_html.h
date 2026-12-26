/**
 * wm_html.h
 * language independent html/css/js skeleton for
 * WiFiManager, a library for the ESP32 platform
 * for configuration of WiFi credentials using a Captive Portal
 *
 * This file is the single source of truth for all markup, styling and script
 * that does not need translating. Language files (wm_strings_xx.h) must only
 * contain words, and build their markup through the WM_HTML_* macros below.
 *
 * Everything here is compile time string literal concatenation, so there is no
 * runtime cost compared to the old per-language duplicated constants.
 *
 * Overrides:
 *   WM_CSS_CUSTOM  - define to supply your own HTTP_STYLE (see below)
 *   WM_NOHELP      - define to compile out the help table
 *
 * @author Creator tzapu
 * @author tablatronix
 * @version 0.0.0
 * @license MIT
 */

#ifndef _WM_HTML_H_
#define _WM_HTML_H_

// ---------------------------------------------------------------------------
// 100% language independent constants
// ---------------------------------------------------------------------------

const char HTTP_SCRIPT_RAW[]       PROGMEM =
"function c(l){"
"var s=document.getElementById('s'),p=document.getElementById('p');"
"s.value=l.getAttribute('data-ssid')||l.innerText||l.textContent;"
"document.querySelectorAll('.ap.sel').forEach(function(e){e.classList.remove('sel');});"
"if(l.parentElement)l.parentElement.classList.add('sel');"
"var lk=l.nextElementSibling&&l.nextElementSibling.classList.contains('l');"
"p.disabled=!lk;if(!lk)p.value='';else p.focus();}"
"function f(){var x=document.getElementById('p');x.type=x.type==='password'?'text':'password';}"
"document.addEventListener('submit',function(ev){"
"var fm=ev.target;if(fm.dataset.cf&&!confirm(fm.dataset.cf)){ev.preventDefault();return;}"
"var b=fm.querySelector('button[type=submit],button:not([type])');"
"if(b&&fm.method.toLowerCase()==='post'){b.classList.add('ld');setTimeout(function(){b.disabled=true;},0);}"
"if(fm.id==='ufm'&&window.XMLHttpRequest){"
"var fi=fm.querySelector('input[type=file]');if(!fi||!fi.files||!fi.files[0])return;"
"ev.preventDefault();var pg=document.getElementById('upg'),st=document.getElementById('ust');"
"if(pg){pg.classList.remove('h');pg.removeAttribute('value');}"
"var x=new XMLHttpRequest();x.open('POST',fm.getAttribute('action'));"
"x.upload.onprogress=function(e){if(e.lengthComputable&&pg){pg.max=e.total;pg.value=e.loaded;if(st)st.textContent=Math.round(e.loaded*100/e.total)+'%';}};"
"x.onload=function(){document.open();document.write(x.responseText);document.close();};"
"x.onerror=function(){if(b){b.disabled=false;b.classList.remove('ld');}if(st)st.textContent='Error';};"
"x.send(new FormData(fm));}});";

const char HTTP_ASSET_LINKS[]      PROGMEM = "<link rel='stylesheet' href='/style.css'><script defer src='/app.js'></script>";

const char HTTP_HEAD_END[]         PROGMEM = "</head><body class='auto {c}'><main class='wrap'>"; // {c} = _bodyclass
const char HTTP_ROOT_MAIN[]        PROGMEM = "<header class='hdr'><h1>{t}</h1><h3>{v}</h3></header>";
const char HTTP_END[]              PROGMEM = "</main></body></html>";
const char HTTP_BR[]               PROGMEM = "<br/>";

// dead weight kept for api compatibility, was never populated
const char HTTP_PORTAL_OPTIONS[]   PROGMEM = "";

// wifi scan list
const char HTTP_ITEM_QI[]          PROGMEM = "<div role='img' aria-label='{r}%' title='{r}% ({e})' class='q q-{q} {i} {h}'><i></i><i></i><i></i><i></i></div>"; // rssi icons
const char HTTP_ITEM_QP[]          PROGMEM = "<div class='q qp {i} {h}'>{r}%</div>"; // rssi percentage {h} = hidden showperc pref
const char HTTP_ITEM[]             PROGMEM = "<div class='ap'><button type='button' class='apl' onclick='c(this)' data-ssid='{V}'>{v}</button>{qi}{qp}</div>";

// forms
const char HTTP_FORM_START[]       PROGMEM = "<form method='POST' action='{v}'>";
const char HTTP_FORM_WIFI_END[]    PROGMEM = "";
const char HTTP_FORM_STATIC_HEAD[] PROGMEM = "<hr>";
const char HTTP_FORM_LABEL[]       PROGMEM = "<label for='{i}'>{t}</label>";
const char HTTP_FORM_PARAM_HEAD[]  PROGMEM = "<hr>";
const char HTTP_FORM_PARAM[]       PROGMEM = "<input id='{i}' name='{n}' maxlength='{l}' value='{v}' {c}>\n"; // do not remove newline!

// info page
const char HTTP_INFO_esphead[]    PROGMEM = "<h3>{1}</h3><hr><dl>";
const char HTTP_INFO_wifihead[]   PROGMEM = "</dl><h3>WiFi ({1})</h3><hr><dl>";
const char HTTP_INFO_memsmeter[]  PROGMEM = "<br/><progress value='{1}' max='{2}'></progress></dd>";

// ---------------------------------------------------------------------------
// markup templates, language files pass only the words
// ---------------------------------------------------------------------------

// <head> ... {v} is replaced with the page title
#define WM_HTML_HEAD_START(lang) \
  "<!DOCTYPE html><html lang='" lang "'><head>" \
  "<meta name='format-detection' content='telephone=no'>" \
  "<meta charset='UTF-8'>" \
  "<meta name='viewport' content='width=device-width,initial-scale=1'>" \
  "<meta name='theme-color' content='#1a73e8'>" \
  "<title>{v}</title>"

// portal menu entries, route is a literal like "/wifi"
#define WM_HTML_MENU_ITEM(route, label) \
  "<form action='" route "' method='get'><button>" label "</button></form>\n"
#define WM_HTML_MENU_ITEM_S(route, label) \
  "<form action='" route "' method='get'><button class='S'>" label "</button></form>\n"
#define WM_HTML_MENU_ITEM_D(route, label) \
  "<form action='" route "' method='post' data-cf='" label "?'><button type='submit' class='D'>" label "</button></form>\n"

// wifi credentials form, {v}/{p} are ssid/password placeholders
#define WM_HTML_FORM_WIFI(lab_pass, lab_show) \
  "<label for='s'>SSID</label>" \
  "<input id='s' name='s' maxlength='32' autocomplete='off' autocorrect='off' autocapitalize='none' spellcheck='false' placeholder='{v}'>" \
  "<label for='p'>" lab_pass "</label>" \
  "<input id='p' name='p' maxlength='64' type='password' autocomplete='current-password' placeholder='{p}'>" \
  "<div class='chk'><input type='checkbox' id='showpass' onclick='f()'>" \
  "<label for='showpass'>" lab_show "</label></div>"

#define WM_HTML_FORM_END(lab_save) \
  "<button type='submit'>" lab_save "</button></form>"

#define WM_HTML_SCAN_LINK(lab_refresh) \
  "<form action='/wifi?refresh=1' method='POST'><button type='submit' class='S' name='refresh' value='1'>" lab_refresh "</button></form>"

#define WM_HTML_SAVED(text)      "<div class='msg' role='status' aria-live='polite'>" text "</div>"
#define WM_HTML_PARAMSAVED(text) "<div class='msg S' role='status' aria-live='polite'>" text "</div>"
#define WM_HTML_STATUS_NONE(text) "<div class='msg' role='status'>" text "</div>"

#define WM_HTML_ERASEBTN(label)  "<form action='/erase' method='post' data-cf='" label "?'><button type='submit' class='D'>" label "</button></form>"
#define WM_HTML_UPDATEBTN(label) "<form action='/update' method='get'><button class='S'>" label "</button></form>"
#define WM_HTML_BACKBTN(label)   "<hr><form action='/' method='get'><button class='S'>&larr; " label "</button></form>"

// {c=class} {v=ssid} {r=status_off}
#define WM_HTML_STATUS_ON(conn, to, withip) \
  "<div class='msg S' role='status'><strong>" conn "</strong> " to " {v}<br/><em><small>" withip " {i}</small></em></div>"
#define WM_HTML_STATUS_OFF(notconn, to) \
  "<div class='msg {c}' role='status'><strong>" notconn "</strong> " to " {v}{r}</div>"

// ota update page
#define WM_HTML_UPDATE(text, btn, note) \
  "<h3>" text "</h3>" \
  "<form id='ufm' method='POST' action='u' enctype='multipart/form-data' onchange=\"(function(el){var f=el.querySelector('input[type=file]');document.getElementById('uploadbin').style.display=(f&&f.value)?'block':'none';})(this)\">" \
  "<input type='file' name='update' accept='.bin,application/octet-stream'>" \
  "<progress id='upg' class='h' value='0' max='100'></progress><div id='ust' class='ust'></div>" \
  "<button id='uploadbin' type='submit' class='h D'>" btn "</button></form>" \
  "<small class='mut'><a href='http://192.168.4.1/update' target='_blank' rel='noopener'>" note "</a></small>"

#define WM_HTML_UPDATE_FAIL(title, text) \
  "<div class='msg D' role='alert'><strong>" title "</strong><br/>" text "</div>"
#define WM_HTML_UPDATE_SUCCESS(title, text) \
  "<div class='msg S' role='status'><strong>" title "</strong><br/>" text "</div>"

// info page rows
#define WM_HTML_INFO(label)          "<dt>" label "</dt><dd>{1}</dd>"
#define WM_HTML_INFO_BYTES(label)    "<dt>" label "</dt><dd>{1} bytes</dd>"
#define WM_HTML_INFO_BYTES_AVAIL(label) "<dt>" label "</dt><dd>{1} bytes available</dd>"
#define WM_HTML_INFO_MHZ(label)      "<dt>" label "</dt><dd>{1}MHz</dd>"
#define WM_HTML_INFO_UPTIME(label, mins, secs) "<dt>" label "</dt><dd>{1} " mins " {2} " secs "</dd>"
#define WM_HTML_INFO_MEMSKETCH(label, sub) "<dt>" label "</dt><dd>" sub "<br/>{1} / {2}"
#define WM_HTML_INFO_TEMP(label)     "<dt>" label "</dt><dd>{1} &deg;C / {2} &deg;F</dd>"
#define WM_HTML_INFO_LASTRESET(label) "<dt>" label "</dt><dd>{1}</dd>"

// help table, 13 words, markup lives here only
#define WM_HTML_HELP(title, th_page, th_func, d_root, d_wifi, d_wifisave, d_param, d_info, d_u, d_close, d_exit, d_restart, d_erase) \
  "<h3>" title "</h3><hr>" \
  "<table class='table'><thead><tr><th>" th_page "</th><th>" th_func "</th></tr></thead><tbody>" \
  "<tr><td><a href='/'>/</a></td><td>" d_root "</td></tr>" \
  "<tr><td><a href='/wifi'>/wifi</a></td><td>" d_wifi "</td></tr>" \
  "<tr><td><a href='/wifisave'>/wifisave</a></td><td>" d_wifisave "</td></tr>" \
  "<tr><td><a href='/param'>/param</a></td><td>" d_param "</td></tr>" \
  "<tr><td><a href='/info'>/info</a></td><td>" d_info "</td></tr>" \
  "<tr><td><a href='/update'>/update</a></td><td>" d_u "</td></tr>" \
  "<tr><td><a href='/close'>/close</a></td><td>" d_close "</td></tr>" \
  "<tr><td>/exit</td><td>" d_exit "</td></tr>" \
  "<tr><td>/restart</td><td>" d_restart "</td></tr>" \
  "<tr><td>/erase</td><td>" d_erase "</td></tr>" \
  "</tbody></table>" \
  "<p class='mut'><small>GitHub: <a href='https://github.com/mrcodetastic/WiFiManager_ESP32'>WiFiManager_ESP32</a></small></p>"

// ---------------------------------------------------------------------------
// stylesheet
// define WM_CSS_CUSTOM before including this file to provide your own
// HTTP_STYLE, or use WiFiManager::setCustomHeadElement() to append overrides
// ---------------------------------------------------------------------------
#ifndef WM_CSS_CUSTOM
const char HTTP_STYLE_RAW[]        PROGMEM =
// theme tokens
":root{--bg:#f4f6f9;--card:#fff;--fg:#101418;--mut:#5b6472;--bd:#dde2ea;--hv:#f0f4fa;--pri:#1a73e8;--pri2:#1558b0;--ok:#1e7f3f;--err:#c62828;--r:10px}"
"*,*::before,*::after{box-sizing:border-box}"
"body{margin:0;padding:16px;background:var(--bg);color:var(--fg);"
"font:16px/1.5 system-ui,-apple-system,'Segoe UI',Roboto,Helvetica,Arial,sans-serif;-webkit-text-size-adjust:100%}"
".wrap{max-width:480px;margin:0 auto;padding:22px 20px;background:var(--card);border:1px solid var(--bd);border-radius:16px;"
"box-shadow:0 1px 2px rgba(16,20,24,.06),0 8px 24px rgba(16,20,24,.06)}"
".hdr{margin-bottom:18px;padding-bottom:14px;border-bottom:1px solid var(--bd);text-align:center}"
"h1{margin:0 0 4px;font-size:1.3rem;line-height:1.25;text-align:center;letter-spacing:-.01em}"
"h3{margin:16px 0 10px;font-size:.92rem;font-weight:600;color:var(--mut)}"
".hdr h3{margin:0;font-weight:500;font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:.82rem}"
"hr{border:0;border-top:1px solid var(--bd);margin:18px 0}"
"a{color:var(--pri);font-weight:600;text-decoration:none}a:hover{text-decoration:underline}"
".mut{color:var(--mut)}"
// fields
"label{display:block;margin:14px 0 6px;font-size:.78rem;font-weight:700;letter-spacing:.04em;text-transform:uppercase;color:var(--mut)}"
"input,select{display:block;width:100%;min-height:44px;padding:10px 12px;font:inherit;color:inherit;background:var(--card);border:1px solid var(--bd);border-radius:var(--r);transition:border-color .15s,box-shadow .15s}"
"input:focus,select:focus{outline:0;border-color:var(--pri);box-shadow:0 0 0 3px rgba(26,115,232,.2)}"
"input[type=checkbox],input[type=radio]{display:inline-block;width:20px;height:20px;min-height:0;margin:0 10px 0 0;padding:0;accent-color:var(--pri);vertical-align:text-bottom}"
".chk{margin:14px 0;display:flex;align-items:center}.chk label{display:inline;margin:0;font-size:.92rem;font-weight:500;letter-spacing:0;text-transform:none;color:var(--fg);cursor:pointer}"
"input[type=file]{padding:10px;border:1px dashed var(--bd);background:var(--bg);cursor:pointer}"
// buttons
"button{cursor:pointer;width:100%;min-height:44px;padding:10px 16px;font:inherit;font-weight:600;color:#fff;border:0;border-radius:var(--r);"
"background:var(--pri);display:inline-flex;align-items:center;justify-content:center;gap:8px;"
"transition:background .15s ease,transform .06s ease,box-shadow .15s ease}"
"button:hover{background:var(--pri2)}button:active{transform:scale(.99)}button:focus-visible{outline:0;box-shadow:0 0 0 3px rgba(26,115,232,.35)}"
"button.S{background:transparent;color:var(--pri);border:1px solid var(--bd)}button.S:hover{background:var(--hv)}"
"button.D{background:var(--err)}button.D:hover{background:#9e1f1f}"
"button.ld::after{content:'';width:16px;height:16px;border:2px solid currentColor;border-right-color:transparent;border-radius:50%;animation:sp .6s linear infinite}"
"@keyframes sp{to{transform:rotate(360deg)}}"
"form{margin:0 0 10px}form button[type=submit]{margin-top:16px}form[action='/wifi?refresh=1'] button{margin-top:0}"
// access point rows
".ap{display:flex;align-items:center;gap:10px;margin:0 -6px;padding:4px 6px;border-bottom:1px solid var(--bd);border-radius:8px;transition:background .12s}"
".ap:last-of-type{border-bottom:0}.ap:hover{background:var(--hv)}"
".ap.sel{background:rgba(26,115,232,.12);border-bottom-color:transparent}"
".ap .apl{flex:1;min-width:0;min-height:40px;padding:8px 4px;margin:0;background:none;border:0;color:var(--fg);font-weight:600;text-align:left;justify-content:flex-start;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;box-shadow:none}"
".ap .apl:hover{background:none;color:var(--pri)}.ap.sel .apl{color:var(--pri)}"
// vector signal bars & lock indicator (theme-aware via currentColor)
".q{flex:0 0 auto;display:inline-flex;align-items:flex-end;gap:2px;height:16px;padding-left:6px;color:var(--fg);font-size:.82rem;font-weight:600;font-variant-numeric:tabular-nums}"
".q.qp{align-items:center}"
".q i{display:inline-block;width:3px;border-radius:1.5px;background:var(--bd)}"
".q i:nth-child(1){height:25%}.q i:nth-child(2){height:50%}.q i:nth-child(3){height:75%}.q i:nth-child(4){height:100%}"
".q-1 i:nth-child(1),.q-2 i:nth-child(-n+2),.q-3 i:nth-child(-n+3),.q-4 i{background:var(--pri)}"
".q-1 i:nth-child(1){background:var(--err)}"
".q.l::before{content:'';width:12px;height:14px;margin-right:5px;align-self:center;background:var(--mut);"
"-webkit-mask:url(\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'%3E%3Cpath d='M8 1a4 4 0 0 0-4 4v2H3a1 1 0 0 0-1 1v6a1 1 0 0 0 1 1h10a1 1 0 0 0 1-1V8a1 1 0 0 0-1-1h-1V5a4 4 0 0 0-4-4zm2.5 6h-5V5a2.5 2.5 0 0 1 5 0v2z'/%3E%3C/svg%3E\") center/contain no-repeat;"
"mask:url(\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'%3E%3Cpath d='M8 1a4 4 0 0 0-4 4v2H3a1 1 0 0 0-1 1v6a1 1 0 0 0 1 1h10a1 1 0 0 0 1-1V8a1 1 0 0 0-1-1h-1V5a4 4 0 0 0-4-4zm2.5 6h-5V5a2.5 2.5 0 0 1 5 0v2z'/%3E%3C/svg%3E\") center/contain no-repeat}"
// msg callouts
".msg{padding:13px 15px;margin:16px 0;border-radius:var(--r);font-size:.93rem;background:rgba(26,115,232,.08);border-left:4px solid var(--pri)}"
".msg strong{display:block;margin-bottom:2px}"
".msg.S{background:rgba(30,127,63,.10);border-left-color:var(--ok)}"
".msg.D{background:rgba(198,40,40,.10);border-left-color:var(--err)}"
".msg.P{background:rgba(26,115,232,.08);border-left-color:var(--pri)}"
// info lists and tables
"dl{margin:0;display:grid;grid-template-columns:minmax(0,44%) 1fr;gap:8px 12px;align-items:baseline}"
"dt{margin:0;font-size:.76rem;font-weight:700;letter-spacing:.03em;text-transform:uppercase;color:var(--mut)}"
"dd{margin:0;word-break:break-word;font-size:.92rem;text-align:right;font-variant-numeric:tabular-nums}"
"@media (max-width:360px){dl{display:block}dt{margin-top:10px}dd{text-align:left}}"
"table{width:100%;border-collapse:collapse;font-size:.9rem}"
"th,td{padding:8px 6px;text-align:left;border-bottom:1px solid var(--bd);vertical-align:top}"
"th{font-size:.75rem;text-transform:uppercase;letter-spacing:.04em;color:var(--mut)}"
"progress{width:100%;height:10px;margin-top:6px;border:0;border-radius:99px;background:#e7ebf1;overflow:hidden}"
"progress::-webkit-progress-bar{background:#e7ebf1}progress::-webkit-progress-value{background:var(--pri);border-radius:99px;transition:width .2s}"
"progress::-moz-progress-bar{background:var(--pri)}"
".ust{text-align:center;font-size:.85rem;font-weight:600;color:var(--mut);margin-top:4px}"
".h{display:none!important}:disabled{opacity:.5;cursor:not-allowed}"
// dark theme: automatic via OS prefers-color-scheme on body.auto, explicit light via body.light, explicit dark via body.invert
"body.invert{--bg:#0f1216;--card:#181d24;--fg:#e7ebf0;--mut:#98a2b0;--bd:#2a313a;--hv:#202731;--pri:#4c9bf5;--pri2:#3b86dd}"
"body.invert input,body.invert select{background:#10141a}body.invert .msg{background:#20262f}"
"body.invert progress,body.invert progress::-webkit-progress-bar{background:#2a313a}"
"@media (prefers-color-scheme:dark){"
"body.auto:not(.light){--bg:#0f1216;--card:#181d24;--fg:#e7ebf0;--mut:#98a2b0;--bd:#2a313a;--hv:#202731;--pri:#4c9bf5;--pri2:#3b86dd}"
"body.auto:not(.light) input,body.auto:not(.light) select{background:#10141a}body.auto:not(.light) .msg{background:#20262f}"
"body.auto:not(.light) progress,body.auto:not(.light) progress::-webkit-progress-bar{background:#2a313a}}";
#endif // WM_CSS_CUSTOM

#endif // _WM_HTML_H_
