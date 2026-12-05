/**
 * @file web_page.h
 * @brief 内嵌单页调试控制台 (HTML/CSS/JS)
 */
#pragma once

static const char WEB_INDEX_HTML[] =
R"rawliteral(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>麦克纳姆轮调试台</title>
<style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
:root{--bg:#070a0f;--card:#101821;--line:#1e2c3a;--fg:#e6edf3;--dim:#8b9bb0;
--acc:#38bdf8;--ok:#22c55e;--bad:#ef4444;--warn:#f59e0b}
html{scroll-behavior:smooth}
html,body{margin:0;background:radial-gradient(1200px 600px at 50% -10%,#12202e 0%,var(--bg) 60%);
color:var(--fg);font-family:system-ui,-apple-system,"Segoe UI",Roboto,"PingFang SC","Microsoft YaHei",sans-serif}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;
height:50px;padding:0 18px;border-bottom:1px solid var(--line);position:sticky;top:0;
background:rgba(7,10,15,.9);backdrop-filter:blur(10px);z-index:5}
h1{font-size:16px;margin:0;font-weight:600;letter-spacing:.02em}
h1 small{color:var(--dim);font-weight:400;font-size:11px;margin-left:8px}
.conn{display:flex;align-items:center;gap:8px;font-size:12px;color:var(--dim)}
.dot{width:9px;height:9px;border-radius:50%;background:var(--bad);box-shadow:0 0 8px var(--bad)}
.dot.on{background:var(--ok);box-shadow:0 0 8px var(--ok)}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(360px,1fr));gap:12px;
padding:12px;max-width:1680px;margin:0 auto;align-items:start}
.card{background:linear-gradient(180deg,#121b25,#0d141c);border:1px solid var(--line);
border-radius:14px;padding:14px}
h2{font-size:11px;letter-spacing:.14em;text-transform:uppercase;color:var(--dim);
margin:0 0 12px;font-weight:600;display:flex;justify-content:space-between;align-items:center}
h2 span{color:#4b6076;letter-spacing:0;text-transform:none;font-weight:400}
.sensors{display:flex;gap:6px}
.sensor-sides{display:flex;justify-content:space-between;font-size:10px;
color:#5c6f84;margin:0 2px 3px;letter-spacing:.05em}
.sensor{flex:1;text-align:center;min-width:0}
.track{position:relative;height:140px;background:#0a121a;border-radius:8px;
border:1px solid var(--line);overflow:hidden}
.fill{position:absolute;left:0;right:0;bottom:0;height:0%;transition:height .08s linear;
background:linear-gradient(180deg,#7dd3fc,#0284c7)}
.sensor.black .fill{background:linear-gradient(180deg,#fca5a5,#dc2626)}
.mark{position:absolute;left:0;right:0;bottom:50%;height:1px;background:rgba(245,158,11,.85)}
.lbl{font-size:10px;color:var(--dim);margin-top:5px}
.val{font-size:10px;font-variant-numeric:tabular-nums;color:#a9bbcf;margin-top:1px}
.row{display:flex;align-items:center;justify-content:space-between;gap:10px;margin:9px 0}
.row label{font-size:12px;color:#b7c6d6}
.mono{font-variant-numeric:tabular-nums;font-size:11px;color:var(--dim)}
.pad{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
.pad button{aspect-ratio:1.15;font-size:20px;display:flex;align-items:center;justify-content:center}
.rot{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:8px}
button{background:#17222e;color:var(--fg);border:1px solid #273a4c;border-radius:11px;
padding:10px 12px;font-size:13px;font-family:inherit;cursor:pointer;user-select:none;
touch-action:none;transition:background .12s,border-color .12s,transform .05s}
button:hover{border-color:#3a5570}
button:active,button.active{background:var(--acc);color:#04121b;border-color:var(--acc);transform:scale(.97)}
button:disabled{opacity:.38;cursor:not-allowed;filter:grayscale(.4)}
button:disabled:active{transform:none}
button.stop{background:#2a1416;border-color:#5a2229;color:#fca5a5}
button.stop:active{background:var(--bad);color:#fff}
button.ghost{background:transparent}
button.primary{background:#0c2a3a;border-color:#1d5675;color:#9fdcff}
button.primary.active{background:var(--acc);color:#04121b}
.btnrow{display:flex;gap:8px;flex-wrap:wrap}
.btnrow button{flex:1;min-width:70px}
.switch{display:flex;align-items:center;justify-content:space-between;gap:10px;
padding:7px 0;font-size:12px;color:#b7c6d6}
input[type=checkbox]{appearance:none;-webkit-appearance:none;width:46px;height:26px;
border-radius:20px;background:#22303f;position:relative;cursor:pointer;transition:.2s;margin:0;flex:none}
input[type=checkbox]:checked{background:var(--ok)}
input[type=checkbox]::after{content:"";position:absolute;top:3px;left:3px;width:20px;height:20px;
border-radius:50%;background:#fff;transition:.2s}
input[type=checkbox]:checked::after{left:23px}
input[type=range]{width:100%;accent-color:var(--acc);height:24px;margin:0}
select{background:#17222e;color:var(--fg);border:1px solid #273a4c;border-radius:9px;
padding:6px 8px;font-family:inherit;font-size:12px;outline:none;max-width:62%}
.slider{margin:10px 0}
.slider .top{display:flex;justify-content:space-between;font-size:12px;color:#b7c6d6;margin-bottom:2px}
.slider .top b{color:var(--acc);font-weight:600;font-variant-numeric:tabular-nums}
.hint{font-size:11px;color:#5c6f84;line-height:1.6;margin-top:8px}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.cgroup{margin:12px 0 0;padding-top:10px;border-top:1px dashed #1b2836}
.cgroup .ctitle{display:flex;justify-content:space-between;align-items:center;gap:8px;
font-size:12px;color:#b7c6d6;margin-bottom:4px;font-weight:600}
.crow{display:flex;align-items:center;gap:6px;flex-wrap:wrap;padding:5px 4px;
border-bottom:1px dashed rgba(30,44,58,.7);font-size:12px}
.crow .clbl{flex:1 1 110px;color:#b7c6d6}
.crow .cval{min-width:72px;text-align:right;color:var(--acc);font-weight:600;
font-variant-numeric:tabular-nums}
.crow input{width:76px;padding:5px 6px;border-radius:8px;border:1px solid #273a4c;
background:#17222e;color:var(--fg);font-size:12px}
.crow button{padding:5px 8px;border-radius:8px;font-size:12px}
.crow.active{background:rgba(56,189,248,.10);box-shadow:inset 0 0 0 1px rgba(56,189,248,.55);
border-radius:8px}
.prow{display:flex;align-items:center;gap:6px;flex-wrap:wrap;padding:4px 2px;
border-bottom:1px dashed rgba(30,44,58,.7);font-size:11px}
.prow .pl{flex:1 1 150px;color:#b7c6d6}
.prow .pv{color:var(--acc);font-variant-numeric:tabular-nums}
.prow button{padding:3px 7px;border-radius:7px;font-size:11px}
.cwiz{display:flex;gap:6px;flex-wrap:wrap;margin:6px 0}
.cwiz button{flex:1;min-width:96px}
.flow{display:flex;flex-wrap:wrap;gap:5px;align-items:center;margin:8px 0}
.flow .node{background:#0c2a3a;border:1px solid #1d5675;border-radius:999px;
padding:5px 10px;font-size:11px;color:#9fdcff;white-space:nowrap}
.flow .arw{color:#4b6076;font-size:11px}
.steps{position:relative;margin:10px 0 0 4px;padding-left:20px}
.steps::before{content:"";position:absolute;left:8px;top:10px;bottom:10px;
width:2px;background:#1e2c3a}
.step{position:relative;margin:0 0 12px}
.step::before{content:"";position:absolute;left:-17px;top:7px;width:10px;height:10px;
border-radius:50%;background:#0c2a3a;border:2px solid #1d5675}
.step .stitle{font-size:12px;color:#b7c6d6;font-weight:600;margin-bottom:4px}
.step .stitle b{color:var(--acc);margin-right:5px}
.badge{font-size:10px;padding:2px 7px;border-radius:20px;background:#1a2836;color:#8b9bb0}
.badge.ok{background:rgba(34,197,94,.15);color:#5ee08a}
.badge.bad{background:rgba(239,68,68,.15);color:#fca5a5}
.badge.warn{background:rgba(245,158,11,.15);color:#fbbf24}
.pausebanner{display:none;margin:8px 0;padding:10px 12px;border-radius:10px;
background:rgba(245,158,11,.16);border:1px solid rgba(245,158,11,.55);
color:#fbbf24;font-size:13px;font-weight:600;line-height:1.5;
animation:pausepulse 1.2s ease-in-out infinite}
@keyframes pausepulse{0%,100%{box-shadow:0 0 0 rgba(245,158,11,0)}50%{box-shadow:0 0 14px rgba(245,158,11,.45)}}
.wheels{display:grid;grid-template-columns:repeat(2,1fr);gap:6px;margin-top:6px}
.wheel{background:#0b141d;border:1px solid var(--line);border-radius:8px;padding:7px 9px;font-size:11px;color:var(--dim)}
.wheel b{float:right;color:#cfe3f5;font-weight:500;font-variant-numeric:tabular-nums}
.srv{margin:12px 0 0;padding-top:10px;border-top:1px dashed #1b2836}
.srv:first-of-type{border-top:none;padding-top:0}
.srv .top{display:flex;justify-content:space-between;font-size:12px;color:#b7c6d6;margin-bottom:5px}
.srv .top b{color:var(--acc);font-weight:600;font-variant-numeric:tabular-nums}
.srow{display:grid;grid-template-columns:40px 1fr 40px 56px;gap:6px;align-items:center}
.srow button{padding:5px 0;font-size:12px;border-radius:9px}
.pulse{margin-top:14px;padding-top:12px;border-top:1px solid var(--line)}
.pulse .ttl{display:flex;justify-content:space-between;font-size:12px;color:#b7c6d6}
.pulse .ttl b{color:var(--warn);font-weight:600}
.field{display:flex;flex-direction:column;gap:4px;font-size:11px;color:var(--dim)}
.field input{width:100%;background:#0a121a;color:var(--fg);border:1px solid #273a4c;border-radius:8px;padding:8px;font-family:inherit}
.statusline{font-size:12px;line-height:1.8;color:#b7c6d6;word-break:break-word}
.pidbox{border-top:1px solid var(--line);margin-top:10px;padding-top:2px}
.slots{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin:8px 0}
.slot{padding:7px;border:1px solid var(--line);border-radius:8px;text-align:center;font-size:11px;color:var(--dim)}
.slot.current{border-color:var(--acc);color:var(--acc)}
.c1{color:#f87171}.c2{color:#4ade80}.c3{color:#60a5fa}
details{margin-top:12px}summary{cursor:pointer;font-size:12px;color:var(--acc);margin-bottom:10px}

/* ===== 调试总览 / 导航 / 日志 ===== */
h1 small.brand-sub{margin-left:0}
.topbars{position:sticky;top:50px;z-index:4;background:rgba(7,10,15,.94);
backdrop-filter:blur(10px);border-bottom:1px solid var(--line)}
.statusbar{display:flex;gap:7px;overflow-x:auto;padding:8px 12px;scrollbar-width:none}
.statusbar::-webkit-scrollbar{display:none}
.stile{flex:0 0 auto;min-width:92px;background:#0d151e;border:1px solid var(--line);
border-radius:10px;padding:6px 9px;line-height:1.25}
.stile span{display:block;font-size:9px;letter-spacing:.08em;text-transform:uppercase;color:#5c6f84}
.stile b{display:block;margin-top:2px;font-size:12px;font-weight:600;color:#cfe3f5;
font-variant-numeric:tabular-nums;white-space:nowrap}
.stile.ok b{color:var(--ok)} .stile.bad b{color:var(--bad)} .stile.warn b{color:var(--warn)}
.nav{display:flex;gap:6px;overflow-x:auto;padding:0 12px 8px;scrollbar-width:none}
.nav::-webkit-scrollbar{display:none}
.nav a{flex:0 0 auto;font-size:11px;color:#9fdcff;text-decoration:none;padding:5px 10px;
border:1px solid #1d5675;border-radius:999px;background:#0c2a3a;white-space:nowrap}
.nav a:hover{background:#123a50}
.nav a.on{background:var(--acc);color:#04121b;border-color:var(--acc);font-weight:600}
section.card{scroll-margin-top:150px}
.quickgrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(118px,1fr));gap:8px}
.quickgrid button{padding:12px 8px;font-size:13px}
.help{margin-top:8px;border:1px dashed #1b2836;border-radius:9px;padding:6px 9px}
.help summary{font-size:11px;color:#6d8199;cursor:pointer;margin:0}
.help[open] summary{margin-bottom:6px}
.help .hint{margin-top:4px}
.card-sub{font-size:11px;color:#5c6f84;margin:-6px 0 10px;line-height:1.5}
.logpanel{position:fixed;right:14px;bottom:14px;z-index:20;width:min(560px,calc(100vw - 28px));
background:rgba(9,14,20,.97);border:1px solid #273a4c;border-radius:12px;
box-shadow:0 12px 40px rgba(0,0,0,.55);backdrop-filter:blur(10px);overflow:hidden}
.loghead{display:flex;align-items:center;gap:6px;padding:7px 10px;border-bottom:1px solid var(--line);
font-size:11px;color:#8b9bb0}
.loghead b{color:var(--acc);font-weight:600;margin-right:auto;letter-spacing:.06em}
.loghead button{padding:3px 8px;font-size:11px;border-radius:7px}
.logbody{max-height:30vh;overflow:auto;padding:5px 10px;font-family:ui-monospace,monospace;
font-size:11px;line-height:1.6;color:#9fb2c7}
.logbody .le{white-space:pre-wrap;word-break:break-all;border-bottom:1px solid rgba(30,44,58,.45);padding:2px 0}
.logbody .le.ok{color:#86efac}.logbody .le.bad{color:#fca5a5}.logbody .le.warn{color:#fbbf24}
.logbody .ts{color:#4b6076;margin-right:6px}
.logpanel.collapsed .logbody{display:none}
h2 .pill{font-size:10px;padding:2px 7px;border-radius:20px;background:#1a2836;color:#8b9bb0;
letter-spacing:0;text-transform:none}
@media(max-width:720px){
  header{height:42px;padding:0 12px}
  h1{font-size:14px} h1 small{display:none}
  .topbars{top:42px}
  .statusbar{padding:6px 8px}
  .stile{min-width:82px;padding:5px 8px}
  .nav{padding:0 8px 6px}
  .logpanel{right:8px;bottom:8px;width:calc(100vw - 16px)}
  .logbody{max-height:26vh}
}
</style>
</head>
<body>
<header>
  <div>
    <h1>麦克纳姆轮调试台 <small class="brand-sub">ESP32-S3 · ESP-IDF</small></h1>
  </div>
  <div class="conn">
    <span id="dot" class="dot"></span><span id="ip">未连接</span>
  </div>
  <button id="hdrEstop" class="stop" style="padding:7px 12px;font-size:12px;flex:none">■ 急停</button>
</header>

<div class="topbars">
  <div class="statusbar">
    <div class="stile" id="tileLink"><span>连接</span><b id="sbLink">--</b></div>
    <div class="stile" id="tileMode"><span>底盘</span><b id="sbMode">--</b></div>
    <div class="stile" id="tileEstop"><span>急停</span><b id="sbEstop">--</b></div>
    <div class="stile" id="tileK230"><span>K230</span><b id="sbK230">--</b></div>
    <div class="stile" id="tileComp"><span>比赛</span><b id="sbComp">--</b></div>
    <div class="stile" id="tileZ"><span>升降 Z</span><b id="sbZ">--</b></div>
    <div class="stile" id="tileLine"><span>循迹探头</span><b id="sbLine">--</b></div>
    <div class="stile" id="tileOdom"><span>里程</span><b id="sbOdom">--</b></div>
  </div>
  <nav class="nav">
    <a href="#card-comp">取料装盘</a>
    <a href="#card-motion">运动控制</a>
    <a href="#card-line">循迹 PID</a>
    <a href="#card-servo">机械臂舵机</a>
    <a href="#card-manual">手动调试</a>
    <a href="#calibCard">标定流程</a>
    <a href="#card-params">参数汇总</a>
  </nav>
</div>
<main>

  <section class="card" id="card-quick" style="order:-10">
    <h2>快捷调试 <span class="pill">常用动作直达</span></h2>
    <div class="quickgrid">
      <button data-target="estopBtn" class="stop">■ 急停</button>
      <button data-target="estopClear" class="primary">✔ 解除急停</button>
      <button data-target="mMan" class="primary">手动遥控</button>
      <button data-target="mLine" class="primary">PID 循迹</button>
      <button data-target="compExecute" class="primary">▶ 执行本站</button>
      <button data-target="compResume" class="primary">跳过本站</button>
      <button data-target="pickOnce" class="primary">⚡ 抓一个</button>
      <button data-target="placeStart" class="primary">🧺 一键摆放</button>
      <button data-target="debugVision">🔍 K230 识别</button>
      <button data-target="odomReset" class="ghost">里程清零</button>
    </div>
    <div class="hint" style="margin-top:6px">
      快捷按钮等同于点击对应卡片里的原按钮；置灰表示当前状态不允许该操作。
      所有命令与错误都会写入右下角“调试日志”。
    </div>
  </section>

  <section class="card" id="card-line" style="order:-7">
    <h2>循迹探头 &amp; PID 调参 <span id="seq">seq -</span></h2>
    <div class="sensor-sides"><span id="sideL">左</span><span id="sideR">右</span></div>
    <div class="sensors" id="sensors"></div>
    <div class="row"><label>判定阈值</label><b class="mono" id="thv">4.00 V</b></div>
    <input type="range" id="th" min="0" max="5" step="0.01" value="4.00">
    <div class="switch"><span>黑线为高电平（极性反转）</span>
      <input type="checkbox" id="inv"></div>
    <div class="switch"><span>探头安装顺序反转（8 → 1）</span>
      <input type="checkbox" id="rev"></div>
    <div class="row"><span class="badge" id="linestate">循迹 --</span>
      <span class="mono" id="errv">err 0.00</span></div>

    <div class="pidbox">
      <div class="row" style="margin:10px 0 6px">
        <span class="badge" id="pidLine">循迹 --</span>
        <span class="badge" id="errside">居中</span>
        <span class="mono">err <b id="pidErr" style="color:var(--acc)">0.00</b></span>
        <span class="mono">ω <b id="pidW" style="color:var(--acc)">0.00</b></span>
      </div>
      <div class="slider"><div class="top"><span>Kp 比例</span><b id="kpv">0.60</b></div>
        <input type="range" id="kp" min="0" max="5" step="0.05" value="0.6"></div>
      <div class="slider"><div class="top"><span>Ki 积分</span><b id="kiv">0.00</b></div>
        <input type="range" id="ki" min="0" max="2" step="0.01" value="0"></div>
      <div class="slider"><div class="top"><span>Kd 微分</span><b id="kdv">0.15</b></div>
        <input type="range" id="kd" min="0" max="1" step="0.01" value="0.15"></div>
      <div class="slider"><div class="top"><span>修正角速度上限 ω</span><b id="omv">1.5 rad/s</b></div>
        <input type="range" id="om" min="0" max="5" step="0.1" value="1.5"></div>
      <div class="slider"><div class="top"><span>加速度（5 轴共用，微步/秒²）</span><b id="accv">19200 微步/秒²</b></div>
        <input type="range" id="acc" min="1600" max="40000" step="400" value="19200"></div>
      <div class="btnrow" style="margin-top:6px">
        <button id="applyPid" class="primary">⚡ 应用 PID（立即生效）</button>
        <button id="saveTune" class="primary">💾 立即保存到 Flash</button>
      </div>
      <div class="statusline" id="pidMsg" style="margin-top:4px;color:var(--dim)"></div>
      <div class="statusline" id="saveMsg" style="margin-top:2px;color:var(--ok)"></div>
      <details class="help"><summary>参数说明 / 调参提示</summary>
        <div class="hint">条形高度=电压(0~5V 满量程)，橙线=阈值；探头变红表示判定为黑线。
          编号默认 1 在最左、8 在最右；勾选“探头安装顺序反转”后左右互换，
          上方“左/右”会跟着变。<br>
          误差 `err`：正值=黑线偏右（向右修正），负值=偏左（向左修正）；
          中间徽标会直接显示偏左/偏右/居中。<br>
          阈值 0.00~5.00V：取<b>黑线电压与白底电压之间</b>的中间值。
          默认黑线为低电平，电压低于阈值变红；若白底也红=阈值偏高，
          压黑线不红=阈值偏低，或勾选“黑线为高电平”。<br>
          Kp 过大会左右摆，先加 Kd 抑制；Ki 一般保持 0。
          拖动/松开滑块会立即下发；也可点“⚡ 应用 PID（立即生效）”手动重发。
          <b>PID 只在“PID 循迹”模式下参与控制</b>；手动遥控模式参数会保存但不影响轮速。
          若提示被拒绝，说明自动流程正在跑或急停锁存。
          参数约 2 秒自动保存，下次上电自动加载。</div>
      </details>
    </div>
  </section>

  <section class="card" id="card-motion" style="order:-8">
    <h2>运动控制 <span id="modebadge" class="badge">手动</span></h2>
    <div class="btnrow" style="margin-bottom:10px">
      <button id="estopBtn" class="stop" style="flex:1 1 100%;padding:13px;font-size:15px;font-weight:600">■ 急停（全部停止）</button>
      <button id="estopClear" class="primary" style="flex:1 1 100%;padding:12px;font-size:14px;display:none">✔ 解除急停，恢复控制</button>
    </div>
    <div class="btnrow" style="margin-bottom:10px">
      <button id="mMan" class="primary active">手动遥控</button>
      <button id="mLine" class="primary">PID 循迹</button>
    </div>
    <div class="pad">
      <button data-vx="-0.35" data-vy="0.35" data-w="0">↖</button>
      <button data-vx="0" data-vy="0.45" data-w="0">↑</button>
      <button data-vx="0.35" data-vy="0.35" data-w="0">↗</button>
      <button data-vx="-0.45" data-vy="0" data-w="0">←</button>
      <button class="stop" id="btnStop">■</button>
      <button data-vx="0.45" data-vy="0" data-w="0">→</button>
      <button data-vx="-0.35" data-vy="-0.35" data-w="0">↙</button>
      <button data-vx="0" data-vy="-0.45" data-w="0">↓</button>
      <button data-vx="0.35" data-vy="-0.35" data-w="0">↘</button>
    </div>
    <div class="rot">
      <button data-vx="0" data-vy="0" data-w="1.6">↺ 左旋</button>
      <button data-vx="0" data-vy="0" data-w="-1.6">右旋 ↻</button>
    </div>
    <div class="slider" style="margin-top:12px">
      <div class="top"><span>底盘航速（手动 / 循迹基础）</span><b id="csv">2400 微步/秒 · 150 整步</b></div>
      <input type="range" id="cs" min="800" max="4800" step="25" value="2400">
    </div>
    <div class="slider">
      <div class="top"><span>升降速度 M5</span><b id="lsv">6400 微步/秒 · 400 整步</b></div>
      <input type="range" id="ls" min="1600" max="10000" step="50" value="6400">
    </div>
    <div class="switch" style="margin-top:2px"><span>底盘使能 (EN / GPIO42)</span>
      <input type="checkbox" id="enChassis"></div>
    <div class="switch"><span>升降使能 (EN / GPIO41)</span>
      <input type="checkbox" id="enLift"></div>
    <div class="row" style="margin-top:6px"><label>升降单次点动步数</label>
      <input id="liftStep" type="number" min="50" max="100000" step="50" value="500"
             style="width:110px;padding:6px;border-radius:8px;border:1px solid #273a4c;background:#17222e;color:#e6edf3">
      <span class="mono" style="color:var(--dim)">微步</span>
    </div>
    <div class="grid2" style="margin-top:6px">
      <button id="liftUp">▲ 上升一步</button>
      <button id="liftDown">▼ 下降一步</button>
    </div>
    <div class="hint">按住方向键持续运动，松开立即停止；指令 400ms 未刷新自动停车。方向键只决定方向，实际轮速由上面的"底盘航速"决定。</div>
    <div class="wheels" id="wheels"></div>
  </section>

  <section class="card" id="card-servo" style="order:-6">
    <h2>机械臂舵机 <span id="srvbadge" class="badge">LU9685</span></h2>
    <div class="hint" style="margin-top:-2px">位置舵机按目标角度慢速缓动；
      <b>滑块只设定目标，点“确认运动”后才开始转动</b>，避免快速转动让车体晃动。</div>

    <div class="srv">
      <div class="top"><span>CH0 底座 · 目标角度 0~180°</span><b id="a0">90°</b></div>
      <div class="srow">
        <button data-rng="s0" data-d="-1">−1°</button>
        <input type="range" id="s0" min="0" max="180" step="1" value="90">
        <button data-rng="s0" data-d="1">+1°</button>
        <button class="stop" data-rng="s0" data-mid="1">中位</button>
      </div>
      <div class="btnrow" style="margin-top:8px">
        <button id="s0Go" class="primary" style="flex:1 1 100%">✔ 确认运动到该角度（慢速）</button>
      </div>
    </div>

    <div class="srv">
      <div class="top"><span>CH8 夹爪 · 目标角度 0~180°</span><b id="a8">90°</b></div>
      <div class="srow">
        <button data-rng="s8" data-d="-1">−1°</button>
        <input type="range" id="s8" min="0" max="180" step="1" value="90">
        <button data-rng="s8" data-d="1">+1°</button>
        <button class="stop" data-rng="s8" data-mid="1">中位</button>
      </div>
      <div class="btnrow" style="margin-top:8px">
        <button id="s8Go" class="primary" style="flex:1 1 100%">✔ 确认运动到该角度（慢速）</button>
      </div>
      <div class="btnrow" style="margin-top:8px">
        <button id="gripOpenRun" class="primary">◀ 张开（标定角）</button>
        <button id="gripCloseRun" class="primary">▶ 夹紧（标定角）</button>
      </div>
    </div>

    <details class="help"><summary>舵机操作说明</summary>
      <div class="hint">
        <b>CH0 底座 / CH8 夹爪</b>：滑块只设定目标，点“确认运动”后按绝对角度转动。<br>
        记录张开/夹紧、闭爪零位、物料盘角度，都在下面的“标定流程”里完成。<br>
        <b>慢速缓动</b>：底座每 30ms 转 1°（约 33°/s），夹爪保持快速响应。
      </div>
    </details>
  </section>

  <section class="card" id="card-comp" style="order:-9">
    <h2>取料装盘 <span id="compState" class="badge">MANUAL</span></h2>
    <div class="statusline" id="compInfo">等待状态…</div>
    <div class="statusline" id="compProgress" style="margin-top:2px;color:var(--acc)"></div>
    <div class="statusline" id="compMsg" style="margin-top:2px;color:var(--warn)"></div>
    <div class="pausebanner" id="compPauseBanner">站点触发：等待人工抓取...</div>
    <div class="btnrow" style="margin:8px 0">
      <button id="applyCalib" class="primary" style="flex:1 1 100%">⚡ 一键应用标定（确认 + 设零点，不启动）</button>
    </div>
    <div class="btnrow" style="margin:8px 0">
      <button id="pickOnce" class="primary" style="flex:1 1 0">⚡ 一键抓取（单个物料）</button>
      <button id="pickTwo" class="primary" style="flex:1 1 0">⚡⚡ 一键抓取（两件）</button>
    </div>
    <div class="btnrow" style="margin:8px 0">
      <button id="placeStart" class="primary" style="flex:1 1 100%">🧺 一键摆放 1 件（K230 对位）</button>
    </div>
    <div class="btnrow" style="margin:10px 0">
      <button id="compStart" class="primary">▶ 启动完整比赛（三趟）</button>
      <button id="compAbort" class="stop">■ 全局中止</button>
    </div>
    <details class="help"><summary>完整比赛 / 一键抓取 / 摆放流程说明</summary>
      <div class="statusline" style="color:var(--dim)">
        <b>完整比赛（三趟）</b>：点“启动完整比赛”后自动执行：
        循迹到源站横线 → 盲走到第 1/2/3 个物料（第 n 趟距离 =
        enter + (n-1)×step）→ 取 1 件装车 → 收臂回零 →
        视野下（底盘左）70mm → 视野左（底盘前）70mm → 循迹到靶站横线 →
        盲走到第 1/2/3 个圆环 → K230 圆环对位 → 从托盘取料放到地面 →
        收臂同样左 70 / 前 70 → 下一趟；第三趟放完倒退越过停车点，
        见第一条横线后原地后退 90mm 停车（不抓料）。
        每趟只取 1 件、放 1 件。<br>
        这两段 70mm 用位置模式；走完后<b>先盲走 2 秒</b>（按正常底盘速度直行，
        不看横线、不循迹），2 秒结束才自动切回循迹，之后正常识别下一站横线。<br>
        一键抓取在 SOURCE_IDENTIFY（盲走后找不到物料时，先朝偶发 detected 方向
        做 10mm 小步试探，再做左右 25mm / 前后 30mm 的四向十字微扫）和
        SOURCE_ALIGN 阶段会驱动底盘，请保持周围安全；
        若长时间停在 SOURCE_IDENTIFY，先看 K230 屏幕的 raw/pass 色块数。<br>
        <b>调试 · 两趟方案</b>：第一趟“一键抓取（两件）”从第 1 个物料前开始，
        每抓完 1 个按下方“间距 mm”盲走一步（正数=前进 Vy&gt;0，即画面左侧方向），
        抓满 2 个后结束；第二趟把车停到第 3 个物料前点“一键抓取（单个物料）”。<br>
        装盘顺序固定为<b>最里侧 → 外侧</b>：第一趟 3 号槽（180°）→ 2 号槽（140°），
        第二趟 1 号槽（≈102°），避免底座旋转碰到已放物料。<br>
        <b>一键摆放（每次 1 件）</b>：点按钮后程序自动执行：
        机械臂到 0°/工位上 → K230 识别圆环并视觉对位 →
        从已装槽按<b>角度从小到大</b>取 1 件放到 0° 地面 →
        收臂回零位（90° / Z 运输位）→ <b>自动切回 PID 循迹</b>。<br>
        一次只放 1 件；托盘上还有料时，再点一次才会放下一件。
      </div>
    </details>
    <div class="flow">
      <span class="node">收臂</span><span class="arw">→</span>
      <span class="node">循迹到源站</span><span class="arw">→</span>
      <span class="node">盲走物料</span><span class="arw">→</span>
      <span class="node">视觉对位</span><span class="arw">→</span>
      <span class="node">夹取装盘</span><span class="arw">→</span>
      <span class="node">回线</span><span class="arw">→</span>
      <span class="node">循迹到靶站</span><span class="arw">→</span>
      <span class="node">盲走圆环</span><span class="arw">→</span>
      <span class="node">视觉对位</span><span class="arw">→</span>
      <span class="node">取盘料</span><span class="arw">→</span>
      <span class="node">放地面</span><span class="arw">→</span>
      <span class="node">收臂回线</span><span class="arw">→</span>
      <span class="node">下一趟</span>
    </div>
    <div class="statusline" id="aimInfo" style="margin-top:8px;font-size:14px;color:var(--dim)">物料：未检测到</div>
    <div class="statusline" id="visionInfo" style="margin-top:6px">K230 等待状态…</div>
    <div class="btnrow" style="margin-top:8px">
      <button id="compExecute" class="primary" style="flex:1 1 100%;padding:12px" disabled>▶ 执行抓取</button>
      <button id="compResume" class="primary" style="flex:1 1 100%;padding:10px" disabled>跳过本站 / 恢复循迹</button>
    </div>
    <details style="margin-top:10px">
      <summary>人工调试（模式 / 里程 / K230 识别）</summary>
      <div class="btnrow" style="margin:8px 0">
        <button id="modeComp" class="primary active">全自动</button>
        <button id="modeDebug" class="primary">人工调试</button>
      </div>
      <div class="statusline" id="odomInfo" style="margin-top:4px">里程：X 0 mm / Y 0 mm</div>
      <div class="btnrow" style="margin-top:6px">
        <button id="odomReset" class="ghost">里程清零（横线处）</button>
        <button id="debugVision" disabled>🔍 开启 K230 识别</button>
      </div>
    </details>
  </section>

  <section class="card" id="calibCard" style="order:-4">
    <h2>标定流程 <span id="calibPhase">逐项标定</span></h2>
    <div class="statusline" id="calibMsg" style="color:var(--acc)">
      Z 行填步数后点 ▲上升 / ▼下降（回车 = 上升，负数回车 = 下降）；
      舵机行填目标角度后回车或点“确认执行”。到位后点“确定保存”，
      标完点最下方“保存全部标定”。
    </div>
    <details class="help"><summary>标定流程使用说明</summary>
      <div class="hint" style="margin-top:0">
        按 1~10 的顺序走：填目标 → 回车或点“确认执行” → 到位 → 点“确定保存”。<br>
        <b>同一个标签只需标定一次</b>：前面保存过的标签，后面再次出现时
        （如“升回工位上”“松开夹爪”）只保留一个“执行到已标定值”按钮，不再重复填写/保存；
        要修改就回到该标签第一次出现的那一步重新标定。
      </div>
    </details>

    <div class="btnrow" style="margin:2px 0 10px">
      <button class="primary" data-goto-z="ztrans">⇧ 工位上</button>
      <button class="primary" data-goto-z="zpick">⇩ 工位下</button>
      <button class="primary" data-goto-z="ztray">⇩ 工位中</button>
      <button class="primary" data-goto-z="zplace">⇩ 靶区放置</button>
    </div>
    <div class="hint" style="margin-top:-4px">一键到已保存的 Z 工位；手动/标定不受软限位阻挡。</div>

    <div class="steps">
      <div class="step">
        <div class="stitle"><b>1</b>上电 · 底座 90° · 升到最高点（工位上）</div>
        <div class="crow" data-row="ztrans">
          <span class="clbl">工位上 Z</span>
          <b class="cval" data-cv="ztrans">--</b>
          <input type="number" step="50" min="1" data-jog="ztrans" placeholder="步数" value="500">
          <button class="primary" data-act="up" data-p="ztrans">▲ 上升</button>
          <button class="primary" data-act="down" data-p="ztrans">▼ 下降</button>
          <button class="ghost" data-act="save" data-p="ztrans">确定保存</button>
        </div>
        <div class="btnrow" style="margin-top:4px">
          <button id="zZero" class="primary">把当前设为工位上 / 零点</button>
          <button id="zSetMax" class="ghost">设为最高点</button>
        </div>
        <div class="statusline" id="zLimInfo" style="color:var(--dim);margin-top:4px">升降限位：--</div>
      </div>

      <div class="step">
        <div class="stitle"><b>2</b>底座转到 0°（赛道取料位）</div>
        <div class="crow" data-row="bpick">
          <span class="clbl">赛道取料位角度</span>
          <b class="cval" data-cv="bpick">--</b>
          <input type="number" step="1" data-angle="bpick" placeholder="目标角度">
          <button class="primary" data-act="exec" data-p="bpick">确认执行</button>
          <button class="ghost" data-act="save" data-p="bpick">确定保存</button>
        </div>
      </div>

      <div class="step">
        <div class="stitle"><b>3</b>下降到工位下（刚好夹料）</div>
        <div class="crow" data-row="zpick">
          <span class="clbl">工位下 Z</span>
          <b class="cval" data-cv="zpick">--</b>
          <input type="number" step="50" min="1" data-jog="zpick" placeholder="步数" value="500">
          <button class="primary" data-act="up" data-p="zpick">▲ 上升</button>
          <button class="primary" data-act="down" data-p="zpick">▼ 下降</button>
          <button class="ghost" data-act="save" data-p="zpick">确定保存</button>
        </div>
        <div class="btnrow" style="margin-top:4px">
          <button id="zSetMin" class="ghost" style="flex:1 1 100%">把当前设为工位下 / 最低点</button>
        </div>
      </div>

      <div class="step">
        <div class="stitle"><b>4</b>夹爪张开</div>
        <div class="crow" data-row="gopen">
          <span class="clbl">张开角度</span>
          <b class="cval" data-cv="gopen">--</b>
          <input type="number" step="1" data-angle="gopen" placeholder="目标角度">
          <button class="primary" data-act="exec" data-p="gopen">确认执行</button>
          <button class="ghost" data-act="save" data-p="gopen">确定保存</button>
        </div>
      </div>

      <div class="step">
        <div class="stitle"><b>5</b>夹爪夹紧</div>
        <div class="crow" data-row="gclose">
          <span class="clbl">夹紧角度</span>
          <b class="cval" data-cv="gclose">--</b>
          <input type="number" step="1" data-angle="gclose" placeholder="目标角度">
          <button class="primary" data-act="exec" data-p="gclose">确认执行</button>
          <button class="ghost" data-act="save" data-p="gclose">确定保存</button>
        </div>
        <div class="btnrow" style="margin-top:4px">
          <button id="gripZero" class="ghost" style="flex:1 1 100%">把当前设为闭爪零位（下限）</button>
        </div>
        <div class="btnrow" style="margin-top:4px">
          <button id="gripReset" class="stop" style="flex:1 1 100%">恢复默认夹爪标定（120/60/0）</button>
        </div>
        <div class="statusline" id="gripDir" style="color:var(--dim)">闭合方向：-- · 零位下限 --°</div>
      </div>

      <div class="step">
        <div class="stitle"><b>6</b>升回工位上</div>
        <div class="crow" data-row="ztrans">
          <span class="clbl">工位上 Z（点动）</span>
          <b class="cval" data-cv="ztrans">--</b>
          <input type="number" step="50" min="1" data-jog="ztrans" placeholder="步数" value="500">
          <button class="primary" data-act="up" data-p="ztrans">▲ 上升</button>
          <button class="primary" data-act="down" data-p="ztrans">▼ 下降</button>
        </div>
      </div>

      <div class="step">
        <div class="stitle"><b>7</b>转到物料盘（唯一标定槽）</div>
        <div class="crow" data-row="tray0">
          <span class="clbl">物料盘角度</span>
          <b class="cval" data-cv="tray0">--</b>
          <input type="number" step="1" data-angle="tray0" placeholder="目标角度">
          <button class="primary" data-act="exec" data-p="tray0">确认执行</button>
          <button class="ghost" data-act="save" data-p="tray0">确定保存</button>
        </div>
        <div class="hint" style="margin-top:2px">
          三趟只用这一个槽位；按实车标定（示例 102°）。其余槽位仅保留给一键调试。
        </div>
      </div>

      <div class="step">
        <div class="stitle"><b>8</b>下降到工位中（盘面）</div>
        <div class="crow" data-row="ztray">
          <span class="clbl">工位中 Z</span>
          <b class="cval" data-cv="ztray">--</b>
          <input type="number" step="50" min="1" data-jog="ztray" placeholder="步数" value="500">
          <button class="primary" data-act="up" data-p="ztray">▲ 上升</button>
          <button class="primary" data-act="down" data-p="ztray">▼ 下降</button>
          <button class="ghost" data-act="save" data-p="ztray">确定保存</button>
        </div>
      </div>

      <div class="step">
        <div class="stitle"><b>9</b>松开夹爪 · 升回工位上</div>
        <div class="crow" data-row="gopen">
          <span class="clbl">松开（同张开角）</span>
          <b class="cval" data-cv="gopen">--</b>
          <input type="number" step="1" data-angle="gopen" placeholder="目标角度">
          <button class="primary" data-act="exec" data-p="gopen">确认执行</button>
        </div>
        <div class="crow" data-row="ztrans">
          <span class="clbl">工位上 Z（点动）</span>
          <b class="cval" data-cv="ztrans">--</b>
          <input type="number" step="50" min="1" data-jog="ztrans" placeholder="步数" value="500">
          <button class="primary" data-act="up" data-p="ztrans">▲ 上升</button>
          <button class="primary" data-act="down" data-p="ztrans">▼ 下降</button>
        </div>
      </div>

      <div class="step">
        <div class="stitle"><b>10</b>转回收臂位 90°</div>
        <div class="crow" data-row="bstow">
          <span class="clbl">收臂位角度</span>
          <b class="cval" data-cv="bstow">--</b>
          <input type="number" step="1" data-angle="bstow" placeholder="目标角度">
          <button class="primary" data-act="exec" data-p="bstow">确认执行</button>
          <button class="ghost" data-act="save" data-p="bstow">确定保存</button>
        </div>
      </div>
    </div>

    <div class="cgroup">
      <div class="ctitle"><span>补充 · 三趟盲走距离（源站 / 靶区）</span></div>
      <div class="grid2">
        <label class="field">源站：向右走多少 mm<input type="number" data-cfg="sside"></label>
        <label class="field">源站：向右后往前走多少 mm<input type="number" data-cfg="sfwd"></label>
        <label class="field">源站第一件前进 mm（sside/sfwd 为 0 时用）<input type="number" data-cfg="senter"></label>
        <label class="field">靶区第一件前进 mm<input type="number" data-cfg="tenter"></label>
        <label class="field">靶区圆环间距 mm<input type="number" data-cfg="tstep"></label>
        <label class="field">旧参数：忽略距离 mm（已改为固定 2s）<input type="number" data-cfg="signore"></label>
      </div>
      <div class="btnrow" style="margin-top:6px">
        <button id="srcBlindRun" class="primary" style="flex:1 1 100%">
          ✔ 确认执行：向右 sside mm → 向前 sfwd mm
        </button>
      </div>
      <div class="btnrow" style="margin-top:6px">
        <button id="distSave" class="primary" style="flex:1 1 100%">💾 保存盲走参数到 Flash</button>
      </div>
      <div class="hint" style="margin-top:2px">
        三趟第 n 趟（n=1/2/3）：<br>
        源站 = 先向右 <b>sside</b> mm，再向前 <b>sfwd</b> mm；
        若 sside/sfwd 都为 0，则用 <b>senter</b> 纯前进。
        在此基础上，第 n 趟再往前加 <b>(n-1)×sstep</b>（sstep 在“高级参数”里填，正=前进；
        本按钮也会一并保存 sstep）。<br>
        靶区 = <b>tenter + (n-1)×tstep</b> mm（正=前进）。<br>
        取料回零后：<b>视野下 = 底盘左 70mm</b> → <b>视野左 = 底盘前 70mm</b>；<br>
        放料回零后同样左 70 / 前 70。<br>
        走完后<b>先盲走 2 秒</b>（正常底盘速度直行，不看横线、不循迹），
        2 秒结束才自动进入循迹；之后下一区域的第一条横线才会停车。<br>
        第三趟放完：先倒退 <b>3×sstep + 70mm</b> 到原停车点，<b>不停车</b>，
        继续倒退找第一条横线；看到横线后<b>不抓料</b>，原地再后退 <b>90mm</b> 停车。
      </div>
    </div>

    <div class="cgroup">
      <div class="ctitle"><span>补充 · 视觉定位</span></div>
      <div class="grid2">
        <label class="field">准星左右 X<input type="number" data-cfg="mcx"></label>
        <label class="field">准星上下 Y<input type="number" data-cfg="mcy"></label>
        <label class="field">准星区域/容差 px（半宽）<input type="number" data-cfg="tol"></label>
        <label class="field">最低置信度<input type="number" data-cfg="minconf"></label>
        <label class="field">图像 X → 前后 ±1<input type="number" data-cfg="xsign"></label>
        <label class="field">图像 Y → 左右 ±1<input type="number" data-cfg="ysign"></label>
        <label class="field">对位/盲走最大轮速 步/秒（视觉对位仍夹紧 700）<input type="number" data-cfg="asps"></label>
      </div>
      <div class="btnrow" style="margin-top:6px">
        <button id="reticleApply" class="primary" style="flex:1 1 100%">🎯 应用准星（实时，不确认标定）</button>
        <button id="reticleMode" class="primary" style="flex:1 1 100%">🎮 进入准星调节模式（WASD / QE）</button>
      </div>
      <div id="reticleModeBar" class="pausebanner"
           style="display:none;animation:none;margin:6px 0;line-height:1.6">
        🎯 <b>A/D</b> 左右 · <b>W/S</b> 上下 · <b>Q/E</b> 区域大小 · <b>Esc</b> 退出<br>
        <span id="reticleModeVal">X=-- Y=-- 区域=--</span>
      </div>
      <div class="hint" style="margin-top:4px">
        准星方框中心 = (X, Y)，半宽 = 区域/容差；物料中心落在方框内时
        K230 显示 ALIGNED，ESP 才允许夹取。点“进入准星调节模式”后，
        K230 屏幕会实时显示准星移动和缩放。
      </div>
      <div class="btnrow" style="margin-top:6px">
        <button id="k230HFlip" class="ghost">⇋ 左右翻转</button>
        <button id="k230VFlip" class="ghost">⇅ 上下翻转</button>
      </div>
      <div class="statusline" id="k230FlipState" style="color:var(--dim)">
        K230 翻转：左右 -- · 上下 --
      </div>
      <div class="statusline" id="k230Msg" style="color:var(--acc)"></div>
      <div class="hint">K230 的阈值/ROI/过滤固定在 <code>servo_align.py</code> 顶部；
        网页只控制左右/上下翻转，K230 收到后会回传实际状态。</div>
    </div>

    <div class="cgroup">
      <div class="ctitle"><span>高级参数（稳定时间 / 速度 / 横线阈值）</span></div>
      <div class="grid2">
        <label class="field">底座稳定 ms<input type="number" data-cfg="bms"></label>
        <label class="field">夹爪稳定 ms<input type="number" data-cfg="gms"></label>
        <label class="field">升降速度 步/秒<input type="number" data-cfg="lsps"></label>
        <label class="field">靶区放置 Z（微步，需低于工位上）<input type="number" data-cfg="zplace"></label>
        <label class="field">横线最少黑探头<input type="number" data-cfg="sblack"></label>
        <label class="field">横线确认帧数<input type="number" data-cfg="sconfirm"></label>
        <label class="field">离站最多黑探头<input type="number" data-cfg="sclear"></label>
        <label class="field">正常线重装帧数<input type="number" data-cfg="srearm"></label>
        <label class="field">工位最小间隔 ms<input type="number" data-cfg="sinterval"></label>
        <label class="field">三趟源站间距 mm（正=前进）<input type="number" data-cfg="sstep"></label>
      </div>
      <div class="btnrow" style="margin-top:6px">
        <button id="stepOdomZero" class="ghost">① 在 1 号物料处里程清零</button>
        <button id="stepRecord" class="primary">② 到 2 号物料后记录里程 Y 为间距</button>
      </div>
      <div class="statusline" id="stepCalibInfo" style="color:var(--dim);margin-top:2px">
        当前里程 Y：-- mm
      </div>
      <div class="hint" style="margin-top:2px">
        上面两项用于标定 <b>source_step_mm</b>（三趟源站间距）：
        1 号处①清零 → 手动到 2 号 → 点②记录里程 Y。也可直接手改输入框。
      </div>
      <div class="btnrow" style="margin-top:8px">
        <button id="zReset" class="stop" style="flex:1 1 100%">恢复默认 Z 标定（限位 + 动作高度）</button>
      </div>
    </div>

    <button id="cfgSave" class="primary" style="width:100%;margin-top:12px">💾 保存全部标定</button>

    <details class="help"><summary>执行 / 保存规则</summary>
      <div class="hint">
        <b>执行</b>：Z 行填步数后点 ▲上升 / ▼下降（输入框里按回车 = 上升，
        填负数再回车 = 下降）；舵机行填目标角度，点“确认执行”或按回车。<br>
        <b>确定保存</b>：到位后把当前角度/Z 位置写入这一项，立即写 Flash。<br>
        Z 值单位是微步（16 微步 = 1 整步）；工位上为 0 时，向下动作都是负数。
        “补充 · 盲走距离 / 视觉定位”和高级参数需要点“保存全部标定”确认
        （盲走距离也可点本区内的“保存盲走参数到 Flash”）。
      </div>
    </details>
  </section>

  <section class="card" id="card-params" style="order:-3">
    <h2>参数汇总 <span id="paramState" class="badge">--</span></h2>
    <div class="statusline" style="color:var(--dim)">
      当前设备里已保存的标定值；下次改程序或烧录可直接照抄。
    </div>
    <pre id="paramDump" style="white-space:pre-wrap;font-size:11px;line-height:1.6;
color:#b7c6d6;background:#0a121a;border:1px solid var(--line);border-radius:10px;
padding:10px;margin:8px 0;overflow:auto">等待状态…</pre>
    <button id="paramCopy" class="primary" style="width:100%">📋 复制全部参数</button>

    <div class="cgroup" style="margin-top:10px">
      <div class="ctitle"><span>标定文本导入</span></div>
      <div class="hint" style="margin-top:0">
        复制上方“参数汇总”的整段纯文本，粘贴到下面点“应用”，即可恢复
        机械臂/舵机/视觉/距离标定并写入 NVS。<br>
        文本就是 `z_ground_pick = -11000`、`tray_angles[0] = 102`、
        `station.min_black = 6` 这种格式；带 # 的注释、当前位姿、位姿记录会自动忽略。
        Z 零点是上电后的物理位置，仍需按当次姿态重新设置。
      </div>
      <textarea id="calibArrayIn" rows="7" placeholder="粘贴上方“参数汇总”的整段文本…"
        style="width:100%;background:#0a121a;color:#e6edf3;border:1px solid var(--line);
        border-radius:10px;padding:8px;font-size:11px;font-family:ui-monospace,monospace"></textarea>
      <div class="btnrow" style="margin-top:6px">
        <button id="calibArrayApply" class="primary" style="flex:1 1 100%">✔ 应用标定文本（确认 + 写入 NVS）</button>
      </div>
      <div class="statusline" id="calibArrayMsg" style="color:var(--acc)"></div>
    </div>
  </section>

  <section class="card" id="card-manual" style="order:-5">
    <h2>手动调试 / 位姿记录 <span class="badge">手动</span></h2>
    <div class="statusline" id="poseNowLine" style="color:var(--dim)">
      当前：底座 --° · 夹爪 --° · Z -- 步
    </div>
    <div class="cgroup">
      <div class="ctitle"><span>舵机 / Z 轴（汇总）</span></div>
      <div class="crow">
        <span class="clbl">底座 CH0</span>
        <input type="number" id="manBase" min="0" max="180" step="1" placeholder="目标角度">
        <button id="manBaseGo" class="primary">确认执行</button>
      </div>
      <div class="crow">
        <span class="clbl">夹爪 CH8</span>
        <input type="number" id="manGrip" min="0" max="180" step="1" placeholder="目标角度">
        <button id="manGripGo" class="primary">确认执行</button>
      </div>
      <div class="crow">
        <span class="clbl">Z 点动</span>
        <input type="number" id="manZStep" min="1" step="50" value="500" placeholder="步数">
        <button id="manZUp" class="primary">▲ 上升</button>
        <button id="manZDown" class="primary">▼ 下降</button>
      </div>
      <div class="btnrow" style="margin-top:6px">
        <button id="poseZero" class="primary" style="flex:1 1 100%">
          ⏮ 一键回零（底座 90° / Z 最高）
        </button>
      </div>
      <div class="btnrow" style="margin-top:6px">
        <button class="ghost" data-goto-z="ztrans">⇧ 工位上</button>
        <button class="ghost" data-goto-z="zpick">⇩ 工位下</button>
        <button class="ghost" data-goto-z="ztray">⇩ 工位中</button>
        <button class="ghost" data-goto-z="zplace">⇩ 靶区</button>
      </div>
    </div>
    <div class="cgroup">
      <div class="ctitle"><span>位姿记录</span></div>
      <div class="crow">
        <input type="text" id="poseLabel" placeholder="名称（可选）" style="width:130px">
        <button id="poseRecord" class="primary">📌 记录当前位姿</button>
        <button id="poseClear" class="stop">清空</button>
      </div>
      <div id="poseList"></div>
      <div class="hint">“确定保存”标定时会自动记录当前位姿；也可以手动记录。
        列表会同步到上面的“参数汇总”，可一起复制。</div>
    </div>
    <div class="hint">准星调节：在“标定流程 · 视觉定位”里点“进入准星调节模式”，
      用 <b>A/D</b> 左右、<b>W/S</b> 上下、<b>Q/E</b> 大小，<b>Esc</b> 退出。</div>
  </section>

</main>

<div class="logpanel collapsed" id="logPanel">
  <div class="loghead">
    <b>调试日志</b>
    <span id="logCount" style="color:#4b6076">0</span>
    <button id="logToggle" class="ghost">展开</button>
    <button id="logClear" class="ghost">清空</button>
  </div>
  <div class="logbody" id="logBody"></div>
</div>

<script>
"use strict";
const $ = id => document.getElementById(id);
const S = { move: null, lift: null, dragging: null, polling: false, status: null,
  compPolling: false, comp: null, cfgEditing: false, netOk: null };

/* ---- 调试日志：所有命令与错误集中到右下角面板 ---- */
const LOG_MAX = 200;
const logThrottle = new Map();
function logMsg(text, kind, key) {
  const body = $("logBody");
  if (!body) return;
  if (key) {
    const now = Date.now();
    if (now - (logThrottle.get(key) || 0) < 1500) return;
    logThrottle.set(key, now);
    if (logThrottle.size > 200) logThrottle.clear();
  }
  const t = new Date();
  const p = n => String(n).padStart(2, "0");
  const el = document.createElement("div");
  el.className = "le " + (kind || "");
  const ts = document.createElement("span");
  ts.className = "ts";
  ts.textContent = `${p(t.getHours())}:${p(t.getMinutes())}:${p(t.getSeconds())}`;
  el.appendChild(ts);
  el.appendChild(document.createTextNode(text));
  body.prepend(el);
  while (body.children.length > LOG_MAX) body.lastChild.remove();
  $("logCount").textContent = body.children.length;
}
function shortUrl(url) {
  let s = url;
  try { s = decodeURIComponent(url); } catch (e) {}
  s = s.replace(/^\//, "").replace(/^api\//, "");
  return s.length > 140 ? s.slice(0, 140) + "…" : s;
}
/* 高频遥测命令不逐条写日志，避免滑块拖动刷屏；准星微调仅在最终保存时记录 */
function quietApi(url) {
  if (url.includes("cmd=reticle")) return !url.includes("save=1");
  return url.startsWith("/api/move?") || url.startsWith("/api/lift?") ||
         url.startsWith("/speed?") || url.startsWith("/api/status") ||
         url.includes("kp=");
}
$("logToggle").onclick = () => {
  const p = $("logPanel");
  p.classList.toggle("collapsed");
  $("logToggle").textContent = p.classList.contains("collapsed") ? "展开" : "收起";
};
$("logClear").onclick = () => {
  $("logBody").innerHTML = "";
  $("logCount").textContent = "0";
};

async function api(url) {
  try {
    const r = await fetch(url, { cache: "no-store" });
    const j = await r.json();
    if (!r.ok || j.ok === 0) {
      $("compMsg").textContent = j.msg || ("HTTP " + r.status);
      const quiet = quietApi(url);
      logMsg("✗ " + shortUrl(url) +
             (j.msg ? " — " + j.msg : " — HTTP " + r.status),
             quiet ? "warn" : "bad",
             quiet ? "err:" + url.split("?")[0] : undefined);
    } else if (!quietApi(url)) {
      logMsg("✓ " + shortUrl(url), "ok");
    }
    return j;
  } catch (e) {
    $("compMsg").textContent = "请求失败：" + e.message;
    logMsg("✗ " + shortUrl(url) + " — " + e.message, "bad");
    return { ok: 0, msg: e.message };
  }
}

/* 快捷调试按钮：等同于点击原卡片里的按钮，并跟随其禁用状态 */
document.querySelectorAll(".quickgrid [data-target]").forEach(b => {
  b.onclick = () => {
    const t = $(b.dataset.target);
    if (!t) return;
    if (t.disabled || t.style.display === "none") {
      logMsg("当前不可用：" + b.textContent.trim(), "warn");
      return;
    }
    t.click();
  };
});
function syncQuick() {
  document.querySelectorAll(".quickgrid [data-target]").forEach(b => {
    const t = $(b.dataset.target);
    if (t) b.disabled = !!t.disabled || t.style.display === "none";
  });
}
$("hdrEstop").onclick = () => {
  const t = $("estopBtn").disabled ? $("estopClear") : $("estopBtn");
  if (!t.disabled) t.click();
};

/* 顶部状态条 */
function setTile(id, text, kind) {
  const t = $(id);
  if (!t) return;
  const b = t.querySelector("b");
  if (b) b.textContent = text;
  t.className = "stile" + (kind ? " " + kind : "");
}

/* 分区导航高亮 */
const navLinks = Array.from(document.querySelectorAll(".nav a"));
if ("IntersectionObserver" in window) {
  const io = new IntersectionObserver(entries => {
    entries.forEach(e => {
      const link = navLinks.find(a => a.getAttribute("href") === "#" + e.target.id);
      if (link) link.classList.toggle("on", e.isIntersecting);
    });
  }, { rootMargin: "-160px 0px -55% 0px", threshold: 0 });
  navLinks.forEach(a => {
    const el = document.querySelector(a.getAttribute("href"));
    if (el) io.observe(el);
  });
}
function stopMove() {
  if (S.move) {
    clearInterval(S.move.timer); S.move.el.classList.remove("active"); S.move = null;
    api("/api/move?vx=0&vy=0&w=0");
  }
}
function stopLift() {
  if (S.lift) {
    clearInterval(S.lift.timer); S.lift.el.classList.remove("active"); S.lift = null;
    api("/api/lift?v=0");
  }
}
function holdMove(el, vx, vy, w) {
  stopMove();
  const send = () => api(`/api/move?vx=${vx}&vy=${vy}&w=${w}`);
  send(); el.classList.add("active");
  S.move = { el, timer: setInterval(send, 100) };
}
function liftStep(dir) {
  const n = Math.max(50, Math.min(100000, Math.round(+$("liftStep").value || 500)));
  $("liftStep").value = n;
  api(`/api/lift_step?steps=${dir * n}`);
}

/* ---- 方向键 ---- */
document.querySelectorAll(".pad button[data-vx], .rot button").forEach(el => {
  el.addEventListener("pointerdown", e => {
    e.preventDefault();
    holdMove(el, el.dataset.vx, el.dataset.vy, el.dataset.w);
  });
});
window.addEventListener("pointerup", () => {
  stopMove(); stopLift();
  /* 只在拖动结束 100ms 后清除拖动态，给 change 发布的命令留出返回时间，
     否则下一次 50ms 轮询可能把滑块拉回旧值。 */
  setTimeout(() => { S.dragging = null; }, 100);
});
window.addEventListener("pointercancel", () => { stopMove(); stopLift(); S.dragging = null; });
$("btnStop").addEventListener("click", () => {
  stopMove(); stopLift(); api("/api/stop");
});
$("liftUp").onclick = () => liftStep(1);
$("liftDown").onclick = () => liftStep(-1);

/* ---- 模式 ---- */
$("mMan").onclick = () => { stopMove(); api("/api/mode?m=0"); };
$("mLine").onclick = () => { stopMove(); api("/api/mode?m=1"); };

/* ---- EN 开关 ---- */
$("enChassis").onchange = e => api(`/api/en?chassis=${e.target.checked ? 1 : 0}`);
$("enLift").onchange = e => api(`/api/en?lift=${e.target.checked ? 1 : 0}`);

/* ---- 速度滑块（底盘 / 升降） ---- */
let speedTimer = null;
const speedPending = {};
function sendSpeedNow() {
  clearTimeout(speedTimer);
  const c = +$("cs").value, l = +$("ls").value;
  api(`/speed?chassis=${c}&lift=${l}`);
  /* 记录本地期望值：服务端回显前不用旧状态覆盖滑块，避免“调了又跳回去” */
  speedPending.cs = { v: c, until: performance.now() + 1500 };
  speedPending.ls = { v: l, until: performance.now() + 1500 };
}
function sendSpeedSoon() {
  clearTimeout(speedTimer);
  speedTimer = setTimeout(sendSpeedNow, 60);
}
/* 与 app_config.h 的 WHEEL_MICROSTEP / LIFT_MICROSTEP 保持一致 */
const MICROSTEP = 16;
function fmtSpeed(micro) {
  const full = micro / MICROSTEP;
  const fullText = Math.abs(full - Math.round(full)) < 0.05
    ? Math.round(full) : full.toFixed(1);
  return Math.round(micro) + " 微步/秒 · " + fullText + " 整步";
}
function applySpeedValue(id, lab, value) {
  const p = speedPending[id];
  if (p && performance.now() < p.until && Math.abs(p.v - value) > 1) {
    return;   /* 命令仍在途中 */
  }
  delete speedPending[id];
  $(id).value = value;
  $(lab).textContent = fmtSpeed(value);
}
[["cs", "csv"], ["ls", "lsv"]].forEach(([id, lab]) => {
  const el = $(id);
  el.addEventListener("pointerdown", () => S.dragging = id);
  el.addEventListener("input", () => {
    $(lab).textContent = fmtSpeed(+el.value);
    sendSpeedSoon();          /* 拖动过程中也实时生效 */
  });
  el.addEventListener("change", () => { S.dragging = null; sendSpeedNow(); });
});

/* ---- 舵机：滑块只设目标，点确认后才慢速运动 ---- */
const SRV = [
  { ch: 0, rng: "s0", lab: "a0", max: 180 },
  { ch: 8, rng: "s8", lab: "a8", max: 180 }
];
const CENTER = { 0: 90, 8: 90 };
const srvPending = { 0: false, 8: false };

SRV.forEach(s => {
  const el = $(s.rng);
  el.addEventListener("pointerdown", () => { S.dragging = s.rng; });
  el.addEventListener("input", () => {
    srvPending[s.ch] = true;
    $(s.lab).textContent = el.value + "°";
  });
  el.addEventListener("change", () => { S.dragging = null; });
  el.addEventListener("wheel", e => {
    e.preventDefault();
    const v = Math.max(0, Math.min(s.max, +el.value + (e.deltaY < 0 ? 1 : -1)));
    el.value = v;
    $(s.lab).textContent = v + "°";
    srvPending[s.ch] = true;
  }, { passive: false });
});

document.querySelectorAll(".srow button[data-rng]").forEach(b => {
  b.onclick = () => {
    const s = SRV.find(x => x.rng === b.dataset.rng);
    const el = $(s.rng);
    const v = b.dataset.mid ? CENTER[s.ch]
                            : Math.max(0, Math.min(s.max, +el.value + (+b.dataset.d)));
    el.value = v;
    $(s.lab).textContent = v + "°";
    srvPending[s.ch] = true;
  };
});

async function servoConfirm(ch) {
  const s = SRV.find(x => x.ch === ch);
  const a = Math.round(+$(s.rng).value);
  srvPending[ch] = true;
  const j = await api(`/api/servo?ch=${ch}&a=${a}`);
  $("compMsg").textContent = j.ok
    ? `CH${ch} 开始慢速转到 ${a}°`
    : (j.msg || "舵机命令失败");
  setTimeout(() => { srvPending[ch] = false; }, 300);
}
$("s0Go").onclick = () => servoConfirm(0);
$("s8Go").onclick = () => servoConfirm(8);

/* ---- 急停 / 解除 ---- */
$("estopBtn").onclick = () => {
  stopMove(); stopLift();
  api("/api/estop");
};
$("estopClear").onclick = () => api("/api/estop/clear");

/* ---- 阈值 / 极性 / 顺序 ---- */
const th = $("th"), inv = $("inv"), rev = $("rev");
th.addEventListener("pointerdown", () => { S.dragging = "th"; });
th.addEventListener("input", () => { $("thv").textContent = Number(th.value).toFixed(2) + " V"; });
th.addEventListener("change", () => {
  S.dragging = null;
  api(`/thresh?th=${Number(th.value).toFixed(2)}`);
});
inv.onchange = () => api(`/api/line?inv=${inv.checked ? 1 : 0}`);
rev.onchange = () => api(`/api/line?rev=${rev.checked ? 1 : 0}`);

/* ---- PID ---- */
const pidMap = [
  ["kp", "kpv", 2, ""],
  ["ki", "kiv", 2, ""],
  ["kd", "kdv", 2, ""],
  ["om", "omv", 1, " rad/s"],
  ["acc", "accv", 0, " 微步/秒²"]
];
const pidPending = {};
let pidTimer = null;

async function sendPidNow() {
  clearTimeout(pidTimer);
  const v = {
    kp: +$("kp").value, ki: +$("ki").value, kd: +$("kd").value,
    om: +$("om").value, acc: +$("acc").value
  };
  const j = await api(`/api/line?kp=${v.kp}&ki=${v.ki}&kd=${v.kd}&om=${v.om}&accel=${v.acc}`);
  const inLineMode = S.status && S.status.mode === 1;
  $("pidMsg").textContent = j.ok
    ? (inLineMode
        ? `已立即应用：Kp=${v.kp.toFixed(2)} Ki=${v.ki.toFixed(2)} ` +
          `Kd=${v.kd.toFixed(2)} ω=${v.om.toFixed(1)} acc=${v.acc}`
        : "参数已下发；当前不是 PID 循迹模式，点“PID 循迹”后生效")
    : (j.msg || "PID 应用被拒绝（自动流程运行中或急停锁存）");
  /* 记录本次下发的值，防止 50ms 轮询用旧值把滑块弹回去后再把旧值发出去 */
  const until = performance.now() + 1500;
  for (const k of Object.keys(v)) pidPending[k] = { v: v[k], until };
  return j;
}
function sendPidSoon() {
  clearTimeout(pidTimer);
  pidTimer = setTimeout(sendPidNow, 80);
}
function applyPidValue(id, lab, dec, unit, value) {
  if (S.dragging === id) return;
  const p = pidPending[id];
  if (p && performance.now() < p.until && Math.abs(p.v - value) > 1e-4) {
    return;   /* 服务端还没回显，保留本地值 */
  }
  delete pidPending[id];
  $(id).value = value;
  $(lab).textContent = Number(value).toFixed(dec) + unit;
}

pidMap.forEach(([id, lab, dec, unit]) => {
  const el = $(id);
  el.addEventListener("pointerdown", () => { S.dragging = id; });
  el.addEventListener("input", () => {
    $(lab).textContent = Number(el.value).toFixed(dec) + unit;
    sendPidSoon();       /* 拖动过程中就生效 */
  });
  el.addEventListener("change", () => { S.dragging = null; sendPidNow(); });
});

$("applyPid").onclick = () => { sendPidNow(); };
$("saveTune").onclick = async () => {
  const j = await api("/settings?save=1");
  $("saveMsg").textContent = j.ok ? "已保存到 Flash，下次上电自动加载"
                                  : (j.msg || "保存失败");
};

/* ---- 渲染 ---- */
const names = ["RR","RF","LF","LR"];
let bars = [];
for (let i = 0; i < 8; i++) {
  const d = document.createElement("div");
  d.className = "sensor"; d.id = "bar" + i;
  d.innerHTML = `<div class="track"><div class="fill"></div><div class="mark"></div></div>
    <div class="lbl">${i + 1}</div><div class="val">0.00</div>`;
  $("sensors").appendChild(d);
  bars.push({ el: d, fill: d.querySelector(".fill"), mark: d.querySelector(".mark"), val: d.querySelector(".val") });
}

function setConn(ok, ip, ms) {
  $("dot").className = "dot" + (ok ? " on" : "");
  $("ip").textContent = ok ? ip : "未连接";
  setTile("tileLink",
          ok ? ((ip || "--") + (ms !== undefined ? " · " + ms + "ms" : "")) : "离线",
          ok ? "ok" : "bad");
  if (S.netOk !== ok) {
    S.netOk = ok;
    logMsg(ok ? "已连接：" + (ip || "--") : "连接断开", ok ? "ok" : "bad");
  }
}

function render(j) {
  S.status = j;
  for (let i = 0; i < 8; i++) {
    const v = j.v[i];
    bars[i].fill.style.height = Math.max(0, Math.min(100, v / 5.0 * 100)) + "%";
    bars[i].val.textContent = v.toFixed(2);
    bars[i].el.classList.toggle("black", !!j.b[i]);
    const m = (j.th / 5.0 * 100);
    bars[i].mark.style.bottom = Math.max(0, Math.min(100, m)) + "%";
  }
  $("seq").textContent = "seq " + j.seq;
  $("errv").textContent = "err " + j.err.toFixed(2);
  const anyBlack = j.b.some(Boolean);
  if (j.mode === 1) {
    $("linestate").textContent = j.ls ? "循迹：在线" : "循迹：未检测到线";
    $("linestate").className = "badge " + (j.ls ? "ok" : "bad");
  } else {
    $("linestate").textContent = anyBlack ? "手动 · 探头检测到黑线" : "手动 · 未检测到黑线";
    $("linestate").className = "badge";
  }

  const modeName = j.mode === 1 ? "PID 循迹" : (j.mode === 2 ? "定步平移" : "手动");
  $("modebadge").textContent = modeName;
  $("modebadge").className = "badge " + (j.mode ? "ok" : "");
  $("mMan").classList.toggle("active", j.mode === 0);
  $("mLine").classList.toggle("active", j.mode === 1);

  $("enChassis").checked = !!j.en[0];
  $("enLift").checked = !!j.en[1];

  $("estopClear").style.display = j.estop ? "" : "none";
  $("estopBtn").disabled = !!j.estop;
  $("estopBtn").textContent = j.estop ? "■ 已急停（点下方解除）" : "■ 急停（全部停止）";

  if (S.dragging !== "th") {
    $("th").value = j.th; $("thv").textContent = j.th.toFixed(2) + " V";
    $("inv").checked = !!j.inv;
    $("rev").checked = !!j.rev;
  }
  if (S.dragging !== "cs") applySpeedValue("cs", "csv", j.cs);
  if (S.dragging !== "ls") applySpeedValue("ls", "lsv", j.lsp);

  applyPidValue("kp", "kpv", 2, "", j.kp);
  applyPidValue("ki", "kiv", 2, "", j.ki);
  applyPidValue("kd", "kdv", 2, "", j.kd);
  applyPidValue("om", "omv", 1, " rad/s", j.om);
  applyPidValue("acc", "accv", 0, " 步/秒²", j.acc);

  $("pidErr").textContent = Number(j.err).toFixed(2);
  $("pidW").textContent = Number(j.w).toFixed(2);
  $("pidLine").textContent = j.mode === 1 ? (j.ls ? "在线" : "未检测到线") : "未启用";
  $("pidLine").className = "badge " + (j.mode === 1 ? (j.ls ? "ok" : "bad") : "");

  /* 左右边提示：reverse 勾选时探头物理顺序 8→1，左右互换 */
  $("sideL").textContent = j.rev ? "右" : "左";
  $("sideR").textContent = j.rev ? "左" : "右";
  const lineErr = Number(j.err);
  const centered = !Number.isFinite(lineErr) || Math.abs(lineErr) < 0.05;
  if (j.mode !== 1) {
    $("errside").textContent = "未启用";
    $("errside").className = "badge";
  } else {
    $("errside").textContent = centered
      ? "居中"
      : (lineErr > 0 ? "偏右 · 右转修正" : "偏左 · 左转修正");
    $("errside").className = "badge " + (centered ? "ok" : "warn");
  }

  if (!srvPending[0] && S.dragging !== "s0") {
    $("s0").value = j.srv[0]; $("a0").textContent = j.srv[0] + "°";
  }
  if (!srvPending[8] && S.dragging !== "s8") {
    $("s8").value = j.srv[2]; $("a8").textContent = j.srv[2] + "°";
  }
  CENTER[0] = j.ctr[0]; CENTER[8] = j.ctr[2];

  $("srvbadge").textContent = j.srv_ok ? "LU9685 在线" : "LU9685 离线";
  $("srvbadge").className = "badge " + (j.srv_ok ? "ok" : "bad");

  let wh = "";
  for (let i = 0; i < 4; i++) {
    wh += `<div class="wheel">M${i + 1} ${names[i]}<b>${j.ws[i]}</b></div>`;
  }
  $("wheels").innerHTML = wh;

  /* 顶部总览 */
  const blackCount = (j.b || []).reduce((n, v) => n + (v ? 1 : 0), 0);
  setTile("tileMode", modeName, j.mode ? "ok" : "");
  setTile("tileEstop", j.estop ? "锁存" : "正常", j.estop ? "bad" : "ok");
  setTile("tileLine", `${blackCount}/8 黑` +
          (j.mode === 1 ? (j.ls ? " · 在线" : " · 丢线") : ""),
          j.mode === 1 ? (j.ls ? "ok" : "warn") : "");
  setTile("tileZ", `${j.zpos} 步`, j.zmove ? "warn" : "");
  $("hdrEstop").textContent = j.estop ? "✔ 解除急停" : "■ 急停";
  $("hdrEstop").className = j.estop ? "primary" : "stop";
  syncQuick();
}

async function poll() {
  if (S.polling) return;
  S.polling = true;
  const t0 = performance.now();
  try {
    const r = await fetch("/api/status", { cache: "no-store" });
    if (!r.ok) throw new Error("http " + r.status);
    const j = await r.json();
    render(j);
    setConn(true, j.ip, Math.round(performance.now() - t0));
  } catch (e) {
    setConn(false);
  } finally {
    S.polling = false;
  }
}
/* ---- 比赛初始化、标定与自动流程 ---- */
const colorNames = ["空", "红", "绿", "蓝"];
async function compCommand(url, success) {
  const j = await api(url);
  $("compMsg").textContent = j.ok ? success : (j.msg || "命令被拒绝");
  await pollComp();
}
$("applyCalib").onclick = async () => {
  if (!window.confirm("请确认机械臂已在工位上、底座 90°、周围安全。\n" +
      "将保存并确认标定、保存调参、切换全自动、把当前设为 Z 零点；不会启动。继续？")) return;
  $("compMsg").textContent = "正在应用标定…";
  let j = await api("/api/competition/config?confirm=1");
  if (!j.ok) { $("compMsg").textContent = "保存标定失败：" + (j.msg || ""); return; }
  j = await api("/settings?save=1");
  if (!j.ok) { $("compMsg").textContent = "调参保存失败：" + (j.msg || ""); return; }
  j = await api("/api/competition/cmd?cmd=debug&on=0");
  if (!j.ok) { $("compMsg").textContent = "切换全自动失败：" + (j.msg || ""); return; }
  j = await api("/api/competition/cmd?cmd=z_zero");
  if (!j.ok) { $("compMsg").textContent = "Z 零点设置失败：" + (j.msg || ""); return; }
  $("compMsg").textContent =
    "标定已应用：已确认、调参已保存、已切全自动、Z 零点已设置（未启动）";
  await pollComp();
};
$("compStart").onclick = () => {
  /* 点了就跑：固件会自动开 EN、清残留动作，不再做启动前检查/二次确认 */
  const debugFlow = !!(S.comp && S.comp.dmode);
  compCommand("/api/competition/cmd?cmd=start",
              debugFlow ? "旧逐站调试流程已启动" : "三趟比赛已启动");
};
/* 一键抓取（单件 / 两件）只检查 K230；EN 由固件自动打开，
   不再要求标定确认 / Z 零点 / 执行器静止。 */
function pickReady() {
  if (!S.comp) {
    $("compMsg").textContent = "状态未就绪，请稍等…";
    return false;
  }
  if (!S.comp.link || !S.comp.link.online) {
    $("compMsg").textContent = "K230 不在线，无法视觉对位（其余条件已自动处理）";
    return false;
  }
  return true;
}
$("pickOnce").onclick = () => {
  if (!pickReady()) return;
  if (!window.confirm("确认小车已停在物料前、物料在相机视野内？\n" +
      "点击后自动打开底盘/升降 EN；将自动转 0°、视觉对位并抓取一个物料，" +
      "装 1 号槽（≈102°）后结束。")) return;
  compCommand("/api/competition/cmd?cmd=pick_once",
              "一键抓取已启动：0° → 视觉对位 → 抓取");
};
$("pickTwo").onclick = () => {
  if (!pickReady()) return;
  const step = (S.comp.cfg && S.comp.cfg.sstep) || 0;
  if (!step) {
    $("compMsg").textContent =
      "抓完后盲走间距（source_step_mm）不能为 0，请先在标定区填写并保存";
    return;
  }
  const dir = step > 0 ? "前进" : "后退";
  if (!window.confirm("确认小车已停在第 1 个物料前、第 2 个物料也在前方视野内？\n" +
      `点击后自动打开底盘/升降 EN；第一趟连续抓取 2 个物料：` +
      `抓完第 1 个后盲走 ${Math.abs(step)} mm（${dir}），` +
      "第 2 个装盘后结束。装盘顺序：3 号槽(180°) → 2 号槽。")) return;
  compCommand("/api/competition/cmd?cmd=pick_two",
              "第一趟已启动：连续抓取 2 个物料（每步盲走 " + Math.abs(step) + " mm）");
};
$("placeStart").onclick = () => {
  compCommand("/api/competition/cmd?cmd=place_start",
              "一键摆放 1 件已启动：放完收臂并切回 PID 循迹");
};
$("compAbort").onclick = () => compCommand("/api/stop", "已全局中止，请重新初始化");
$("compResume").onclick = () => {
  compCommand("/api/competition/cmd?cmd=resume", "已跳过本站，正在跨线恢复循迹…");
};
$("compExecute").onclick = () => {
  compCommand("/api/competition/cmd?cmd=execute", "已开始执行本站动作，请勿手动干预");
};
$("zZero").onclick = () => {
  if (window.confirm("确认机械臂当前在“工位上”，并把它设为 Z 零点？")) {
    compCommand("/api/competition/cmd?cmd=z_zero", "已把当前设为工位上 / 零点");
  }
};
async function zSetLimit(which) {
  const j = await api(`/api/competition/cmd?cmd=z_set_${which}`);
  $("compMsg").textContent = j.ok
    ? `已记录${which === "min" ? "工位下（最低点）" : "工位上（最高点）"} ${j.value} 步` +
      `（限位 ${j.zmin} ~ ${j.zmax}）` +
      (j.clamped ? "；动作 Z 已按限位夹紧" : "")
    : (j.msg || "标定失败");
  await pollComp();
}
$("zSetMin").onclick = () => zSetLimit("min");
$("zSetMax").onclick = () => zSetLimit("max");
$("zReset").onclick = async () => {
  if (!window.confirm("恢复默认升降限位与动作 Z？当前 Z 标定会被覆盖。")) return;
  const j = await api("/api/competition/cmd?cmd=z_reset");
  $("compMsg").textContent = j.ok
    ? `已恢复默认：限位 ${j.zmin} ~ ${j.zmax}，动作 ${j.zpick}/${j.ztray}/${j.zplace}`
    : (j.msg || "复位失败");
  await pollComp();
};
$("modeComp").onclick = () => compCommand("/api/competition/cmd?cmd=debug&on=0", "已切换到比赛模式（全自动）");
$("modeDebug").onclick = () => compCommand("/api/competition/cmd?cmd=debug&on=1", "已切换到调试模式（横线停车，人工遥控）");
$("odomReset").onclick = () => compCommand("/api/competition/cmd?cmd=odom_reset", "里程已清零，可手动盲走测量距离");
$("debugVision").onclick = () => compCommand("/api/competition/cmd?cmd=vision", "K230 已切换到本站识别模式");
$("gripZero").onclick = async () => {
  const j = await api("/api/competition/cmd?cmd=gripper_zero");
  $("compMsg").textContent = j.ok
    ? "已把当前夹爪角度记为闭爪零位下限，之后角度不会低于该值"
    : (j.msg || "零位标定失败");
  if (j.ok) {
    await pollComp();
    await poll();
  }
};
async function gripRun(state) {
  const j = await api(`/api/competition/cmd?cmd=gripper_${state}`);
  const cfg = (S.comp && S.comp.cfg) || {};
  const angle = state === "open" ? cfg.gopen : cfg.gclose;
  $("compMsg").textContent = j.ok
    ? `夹爪已转到${state === "open" ? "张开" : "夹紧"}角 ${angle}°`
    : (j.msg || "夹爪动作失败");
  if (j.ok) {
    $("gripOpenRun").classList.toggle("active", state === "open");
    $("gripCloseRun").classList.toggle("active", state === "close");
    await poll();
  }
}
$("gripOpenRun").onclick = () => gripRun("open");
$("gripCloseRun").onclick = () => gripRun("close");
$("gripReset").onclick = async () => {
  if (!window.confirm("恢复默认夹爪标定（张开 120° / 夹紧 60° / 零位 0）？")) return;
  const j = await api("/api/competition/cmd?cmd=gripper_reset");
  $("compMsg").textContent = j.ok ? "夹爪标定已恢复默认" : (j.msg || "复位失败");
  await pollComp();
};

const cfgElements = Array.from(document.querySelectorAll("[data-cfg]"));
cfgElements.forEach(el => {
  /* 失焦不再自动丢弃未保存的输入：只有“保存并确认”成功后才恢复轮询覆盖。 */
  el.addEventListener("focus", () => S.cfgEditing = true);
  el.addEventListener("input", () => S.cfgEditing = true);
});
$("cfgSave").onclick = async () => {
  const params = new URLSearchParams({ confirm: "1" });
  cfgElements.forEach(el => params.set(el.dataset.cfg, el.value));
  const j = await api("/api/competition/config?" + params.toString());
  let msg = j.ok ? "标定已保存并确认" : (j.msg || "保存被拒绝");
  if (j.ok) {
    const tuned = await api("/settings?save=1");
    msg += tuned.ok ? "；调参也已写入 Flash" : "；调参保存失败";
    S.cfgEditing = false;
  }
  $("compMsg").textContent = msg;
  await pollComp();
};

/* 实时调 K230 准星：不改确认状态，立即下发 */
$("reticleApply").onclick = async () => {
  const val = key => Math.round(+(document.querySelector(
    `[data-cfg="${key}"]`).value));
  const x = val("mcx");
  const y = val("mcy");
  const s = val("tol");
  if (![x, y, s].every(Number.isFinite)) {
    $("calibMsg").textContent = "准星参数无效";
    return;
  }
  const j = await api(`/api/competition/cmd?cmd=reticle&x=${x}&y=${y}&size=${s}`);
  $("calibMsg").textContent = j.ok
    ? `准星已更新：X=${x}, Y=${y}, 区域=${s}px`
    : (j.msg || "准星更新失败");
  if (j.ok) {
    S.cfgEditing = false;
    await pollComp();
  }
};

/* 准星调节模式：WASD 调位置、Q/E 调区域大小，Esc 退出并保存 */
let reticleModeOn = false;
let reticleSaveTimer = 0;
let lastReticleSend = 0;
function reticleField(key, fallback) {
  const el = document.querySelector(`[data-cfg="${key}"]`);
  if (!el || el.value === "") return fallback;
  const v = Number(el.value);
  return Number.isFinite(v) ? Math.round(v) : fallback;
}
function setReticleField(key, value) {
  const el = document.querySelector(`[data-cfg="${key}"]`);
  if (el) el.value = value;
}
function sendReticle(x, y, s, persist) {
  return api(`/api/competition/cmd?cmd=reticle&x=${x}&y=${y}&size=${s}` +
             `&save=${persist ? 1 : 0}`);
}
function reticleBar() {
  if (!$("reticleModeVal")) return;
  $("reticleModeVal").textContent =
    `X=${reticleField("mcx", 320)}  Y=${reticleField("mcy", 240)}  ` +
    `区域=${reticleField("tol", 8)}px`;
}
function nudgeReticle(dx, dy, ds) {
  if (!reticleModeOn) return;
  if (S.comp && S.comp.running && S.comp.state !== "DEBUG_PAUSE") {
    $("calibMsg").textContent = "自动流程运行中，不能调准星";
    return;
  }
  const x = Math.max(0, Math.min(639, reticleField("mcx", 320) + dx));
  const y = Math.max(0, Math.min(479, reticleField("mcy", 240) + dy));
  const s = Math.max(1, Math.min(100, reticleField("tol", 8) + ds));
  setReticleField("mcx", x);
  setReticleField("mcy", y);
  setReticleField("tol", s);
  reticleBar();
  const now = performance.now();
  if (now - lastReticleSend >= 50) {
    lastReticleSend = now;
    sendReticle(x, y, s, false);
  }
  clearTimeout(reticleSaveTimer);
  reticleSaveTimer = setTimeout(() => sendReticle(
    reticleField("mcx", 320), reticleField("mcy", 240),
    reticleField("tol", 8), true), 900);
}
function enterReticleMode() {
  if (S.comp && S.comp.running && S.comp.state !== "DEBUG_PAUSE") {
    $("calibMsg").textContent = "自动流程运行中，不能进入准星调节";
    return;
  }
  reticleModeOn = true;
  S.cfgEditing = true;   /* 调节期间不让 200ms 轮询覆盖输入框 */
  $("reticleMode").textContent = "✔ 退出准星调节模式（Esc）";
  $("reticleModeBar").style.display = "block";
  if (document.activeElement && document.activeElement.blur) {
    document.activeElement.blur();
  }
  reticleBar();
  sendReticle(reticleField("mcx", 320), reticleField("mcy", 240),
              reticleField("tol", 8), false);
  $("calibMsg").textContent =
    "准星调节：A/D 左右，W/S 上下，Q/E 大小，Esc 退出";
}
async function exitReticleMode() {
  if (!reticleModeOn) return;
  reticleModeOn = false;
  clearTimeout(reticleSaveTimer);
  const x = reticleField("mcx", 320);
  const y = reticleField("mcy", 240);
  const s = reticleField("tol", 8);
  const j = await sendReticle(x, y, s, true);
  S.cfgEditing = false;
  $("reticleMode").textContent = "🎮 进入准星调节模式（WASD / QE）";
  $("reticleModeBar").style.display = "none";
  $("calibMsg").textContent = j.ok
    ? `准星已保存：X=${x}, Y=${y}, 区域=${s}px`
    : (j.msg || "准星保存失败");
  await pollComp();
}
$("reticleMode").onclick = () => {
  if (reticleModeOn) {
    exitReticleMode();
  } else {
    enterReticleMode();
  }
};
document.addEventListener("keydown", ev => {
  if (!reticleModeOn) return;
  if (ev.key === "Escape") {
    ev.preventDefault();
    exitReticleMode();
    return;
  }
  const t = ev.target;
  if (t && t.matches && t.matches("input, textarea, select")) return;
  const k = ev.key.toLowerCase();
  let dx = 0, dy = 0, ds = 0;
  if (k === "a") dx = -5;
  else if (k === "d") dx = 5;
  else if (k === "w") dy = -5;
  else if (k === "s") dy = 5;
  else if (k === "q") ds = -2;
  else if (k === "e") ds = 2;
  else return;
  ev.preventDefault();
  nudgeReticle(dx, dy, ds);
});

/* ---- K230 左右/上下翻转（网页控制，K230 回传实际状态） ---- */
async function sendFlip(hm, vm) {
  const j = await api(`/api/k230?hm=${hm}&vm=${vm}`);
  $("k230Msg").textContent = j.ok
    ? `已下发：左右 ${hm ? "开" : "关"} / 上下 ${vm ? "开" : "关"}` +
      (j.online ? "（K230 在线）" : "（K230 离线，待上线后生效）")
    : (j.msg || "翻转失败");
  await pollComp();
}
$("k230HFlip").onclick = () => {
  const f = (S.comp && S.comp.flip) || { hm: 0, vm: 0 };
  sendFlip(f.hm ? 0 : 1, f.vm ? 1 : 0);
};
$("k230VFlip").onclick = () => {
  const f = (S.comp && S.comp.flip) || { hm: 0, vm: 0 };
  sendFlip(f.hm ? 1 : 0, f.vm ? 0 : 1);
};

/* ---- 标定流程：填目标 → 确认执行 → 确定保存 ---- */
const PKIND = { gopen: "grip", gclose: "grip", bstow: "base", bpick: "base",
  bplace: "base", tray0: "base", tray1: "base", tray2: "base",
  ztrans: "z", zpick: "z", ztray: "z", zplace: "z" };

function calibFmt(p, v) {
  if (v === undefined || v === null) return "--";
  return PKIND[p] === "z" ? `${Math.round(v)} 步` : `${Math.round(v)}°`;
}
function calibSay(t) { $("calibMsg").textContent = t; }

async function calibExec(p, row) {
  const inp = row && row.querySelector("input");
  if (!inp || inp.value === "") { calibSay("请先填入目标角度"); return; }
  const v = Number(inp.value);
  if (!Number.isFinite(v) || !Number.isInteger(v) || v < 0 || v > 180) {
    calibSay("角度必须是 0~180 的整数");
    return;
  }
  const url = `/api/servo?ch=${PKIND[p] === "grip" ? 8 : 0}&a=${v}`;
  const j = await api(url);
  const hasSave = !!row.querySelector('button[data-act="save"]');
  calibSay(j.ok
    ? `已执行：转到 ${v}°${hasSave ? "；到位后点“确定保存”" : ""}`
    : (j.msg || "执行被拒绝"));
}

/* Z 行的 ▲/▼：按输入框里的步数立即点动（与运动控制卡片一致） */
async function calibJog(p, row, dir) {
  const inp = row && row.querySelector("input");
  const v = Math.abs(Math.round(Number(inp && inp.value)));
  if (!Number.isFinite(v) || v <= 0) { calibSay("请先填入正的步数"); return; }
  const j = await api(`/api/lift_step?steps=${dir * v}`);
  const hasSave = !!row.querySelector('button[data-act="save"]');
  calibSay(j.ok
    ? `已执行：${dir > 0 ? "上升" : "下降"} ${v} 步${hasSave ? "；到位后点“确定保存”" : ""}`
    : (j.msg || "执行被拒绝"));
}

async function calibSave(p) {
  const j = await api(`/api/competition/teach?step=${encodeURIComponent(p)}`);
  if (j.ok) {
    markCalibTag(p);
    calibSay(`已保存 ${p} = ${calibFmt(p, j.value)}（已写入 Flash）`);
    await pollComp();
    recordPose("标定 " + (PLABEL[p] || p));
  } else {
    calibSay(j.msg || "保存失败");
  }
}

/* 相同标签只标定一次：后续重复出现的行简化为单个“执行到已标定值”按钮。
   已标定状态 = 本次/以前保存过该标签（localStorage）或整份标定已确认（cfgok）。 */
const CALIB_TAGS_KEY = "armCalibTagsV1";
let calibTags = {};
try { calibTags = JSON.parse(localStorage.getItem(CALIB_TAGS_KEY) || "{}") || {}; }
catch (e) { calibTags = {}; }
if (!calibTags || typeof calibTags !== "object") calibTags = {};
function markCalibTag(p) {
  calibTags[p] = 1;
  try { localStorage.setItem(CALIB_TAGS_KEY, JSON.stringify(calibTags)); } catch (e) {}
}
function calibTagDone(p) {
  return !!calibTags[p] || !!(S.comp && S.comp.cfgok);
}
function buildCalibDedup() {
  const seen = new Set();
  document.querySelectorAll(".steps .crow[data-row]").forEach(row => {
    const tag = row.dataset.row;
    if (!seen.has(tag)) { seen.add(tag); return; }
    if (row.dataset.dupApplied === "1") return;
    row.dataset.dupApplied = "1";
    const inp = row.querySelector("input");
    if (inp) inp.remove();
    row.querySelectorAll("button").forEach(b => b.remove());
    const lbl = row.querySelector(".clbl");
    if (lbl) lbl.textContent = lbl.textContent.replace("（点动）", "（已标定）");
    const btn = document.createElement("button");
    btn.className = "primary";
    btn.dataset.act = "execfixed";
    btn.dataset.p = tag;
    btn.textContent = PKIND[tag] === "z" ? "▶ 执行到已标定 Z" : "▶ 执行到已标定角度";
    btn.title = "先在前面的步骤保存该标签，再点此执行";
    row.appendChild(btn);
  });
  refreshCalibDedup();
}
function refreshCalibDedup() {
  document.querySelectorAll('button[data-act="execfixed"]').forEach(b => {
    b.disabled = !calibTagDone(b.dataset.p);
  });
}
buildCalibDedup();

/* 执行重复标签：Z 行按已标定绝对位置计算相对步数；舵机行直接转到已标定角度 */
async function calibExecFixed(p) {
  const cfg = (S.comp && S.comp.cfg) || {};
  const raw = cfg[p];
  if (raw === undefined || raw === null) {
    calibSay("暂无已标定值，请先完成前面的标定");
    return;
  }
  if (PKIND[p] === "z") {
    const target = Math.round(raw);
    const cur = Math.round((S.comp && S.comp.zpos) || 0);
    const delta = target - cur;
    if (delta === 0) { calibSay(`已在已标定高度 ${target} 步`); return; }
    const j = await api(`/api/lift_step?steps=${delta}`);
    calibSay(j.ok
      ? `已执行：移动到已标定工位上 ${target} 步（${delta > 0 ? "上升" : "下降"} ${Math.abs(delta)} 步）`
      : (j.msg || "执行被拒绝"));
  } else {
    const a = Math.round(raw);
    const ch = PKIND[p] === "grip" ? 8 : 0;
    const j = await api(`/api/servo?ch=${ch}&a=${a}`);
    calibSay(j.ok ? `已执行：转到已标定角度 ${a}°` : (j.msg || "执行被拒绝"));
  }
  await pollComp();
}

$("calibCard").addEventListener("click", async ev => {
  const b = ev.target.closest("button[data-act]");
  if (!b) return;
  const row = b.closest(".crow");
  if (b.dataset.act === "exec") {
    await calibExec(b.dataset.p, row);
  } else if (b.dataset.act === "up") {
    await calibJog(b.dataset.p, row, 1);
  } else if (b.dataset.act === "down") {
    await calibJog(b.dataset.p, row, -1);
  } else if (b.dataset.act === "save") {
    await calibSave(b.dataset.p);
  } else if (b.dataset.act === "execfixed") {
    await calibExecFixed(b.dataset.p);
  }
});

/* 抓取间距标定：1 号处清零 → 手动到 2 号 → 记录里程 Y */
$("stepOdomZero").onclick = async () => {
  const j = await api("/api/competition/cmd?cmd=odom_reset");
  calibSay(j.ok ? "里程已清零：请手动遥控到 2 号物料处对好" : (j.msg || "清零失败"));
  await pollComp();
};
$("stepRecord").onclick = async () => {
  const j = await api("/api/competition/cmd?cmd=step_from_odom");
  if (j.ok) {
    const el = document.querySelector('[data-cfg="sstep"]');
    if (el) el.value = j.sstep;
    calibSay(`已记录三趟源站间距 source_step_mm = ${j.sstep} mm（已写入 Flash）`);
    S.cfgEditing = false;
    await pollComp();
  } else {
    calibSay(j.msg || "记录失败");
  }
};
/* 盲走距离：巡线后先向右 mm，再向前微步；单独保存到 Flash */
$("distSave").onclick = async () => {
  const params = new URLSearchParams({ confirm: "1" });
  const read = k => {
    const el = document.querySelector(`[data-cfg="${k}"]`);
    return el ? el.value.trim() : "";
  };
  params.set("sside", read("sside") === "" ? "0" : read("sside"));
  params.set("sfwd", read("sfwd") === "" ? "0" : read("sfwd"));
  /* senter/tenter/tstep/sstep 为空时保留设备原值；tstep/sstep=0 会被固件拒绝 */
  for (const k of ["senter", "tenter", "tstep", "sstep", "signore"]) {
    const v = read(k);
    if (v !== "") params.set(k, v);
  }
  const j = await api("/api/competition/config?" + params.toString());
  calibSay(j.ok
    ? `盲走参数已保存：sside=${read("sside") || 0} mm，sfwd=${read("sfwd") || 0} mm，` +
      `senter=${read("senter") || "-"}，sstep=${read("sstep") || "-"}，` +
      `tenter=${read("tenter") || "-"}，tstep=${read("tstep") || "-"}`
    : (j.msg || "保存失败"));
  if (j.ok) {
    S.cfgEditing = false;
    await pollComp();
  }
};

/* 源站盲走手动测试：确认后先右、再前；每段等平移完成。 */
async function translateWait(dx, dy) {
  const j = await api(`/api/translate?dx=${dx}&dy=${dy}`);
  if (!j.ok) return j;
  const t0 = performance.now();
  while (performance.now() - t0 < 15000) {
    await sleep(100);
    const s = await api("/api/status");
    if (!s.tmoving) return { ok: 1 };
  }
  return { ok: 0, msg: "平移超时" };
}
$("srcBlindRun").onclick = async () => {
  const read = k => {
    const el = document.querySelector(`[data-cfg="${k}"]`);
    return el ? Number(el.value) : NaN;
  };
  const right = read("sside"), forward = read("sfwd");
  const say = t => { $("calibMsg").textContent = t; $("compMsg").textContent = t; };
  if (!Number.isFinite(right) || !Number.isFinite(forward)) {
    say("请输入有效的向右/向前 mm");
    return;
  }
  if (right === 0 && forward === 0) {
    say("向右和向前都为 0，没有可执行的距离");
    return;
  }
  if (!window.confirm(`将向右 ${right} mm，再向前 ${forward} mm。确认执行？`)) return;
  /* 先保存，保证自动流程用的也是这组距离 */
  const params = new URLSearchParams({
    sside: String(right), sfwd: String(forward), confirm: "1",
  });
  const saved = await api("/api/competition/config?" + params.toString());
  if (!saved.ok) {
    say(saved.msg || "保存盲走参数失败");
    return;
  }
  if (right !== 0) {
    const r = await translateWait(right, 0);
    if (!r.ok) { say(r.msg || "向右平移失败"); return; }
  }
  if (forward !== 0) {
    const r = await translateWait(0, forward);
    if (!r.ok) { say(r.msg || "向前平移失败"); return; }
  }
  say(`已执行：向右 ${right} mm → 向前 ${forward} mm`);
  S.cfgEditing = false;
  await pollComp();
};

/* 回车：舵机行 = 确认执行；Z 行 = 正数上升、负数下降 */
$("calibCard").addEventListener("keydown", ev => {
  if (ev.key !== "Enter" || !ev.target.matches("input")) return;
  const row = ev.target.closest(".crow");
  if (!row) return;
  const exec = row.querySelector('button[data-act="exec"]');
  if (exec) {
    ev.preventDefault();
    exec.click();
    return;
  }
  const up = row.querySelector('button[data-act="up"]');
  const down = row.querySelector('button[data-act="down"]');
  if (up || down) {
    ev.preventDefault();
    const v = Number(ev.target.value);
    const btn = (v < 0 ? down : up);
    if (btn) btn.click();
  }
});

/* ---- 位姿记录 + 手动调试汇总 ---- */
const POSE_KEY = "armPoseLogV1";
let poses = [];
try {
  poses = JSON.parse(localStorage.getItem(POSE_KEY) || "[]");
} catch (e) {
  poses = [];
}
if (!Array.isArray(poses)) poses = [];
const PLABEL = {
  ztrans: "工位上 Z", zpick: "工位下 Z", ztray: "工位中 Z",
  gopen: "夹爪张开", gclose: "夹爪夹紧",
  bpick: "赛道取料位", bstow: "收臂位",
  tray0: "物料盘 1 号", tray1: "物料盘 2 号", tray2: "物料盘 3 号",
};
const esc = s => String(s).replace(/[&<>"']/g,
  c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));

function savePoses() {
  try { localStorage.setItem(POSE_KEY, JSON.stringify(poses)); } catch (e) {}
}
function currentPose() {
  const st = S.status || {};
  const srv = st.srv || [];
  return {
    base: Math.round(srv[0] !== undefined ? srv[0] : 90),
    grip: Math.round(srv[2] !== undefined ? srv[2] : 90),
    z: Math.round((S.comp && S.comp.zpos) || 0),
  };
}
function poseStamp(t) {
  const d = new Date(t || Date.now());
  const p = n => String(n).padStart(2, "0");
  return `${p(d.getHours())}:${p(d.getMinutes())}:${p(d.getSeconds())}`;
}
function recordPose(label) {
  const p = currentPose();
  const last = poses[poses.length - 1];
  if (last && last.label === label && last.base === p.base &&
      last.grip === p.grip && last.z === p.z) {
    return;
  }
  p.t = Date.now();
  p.label = label || `位姿 ${poses.length + 1}`;
  poses.push(p);
  if (poses.length > 50) poses.shift();
  savePoses();
  renderPoses();
  if (S.comp) renderParams(S.comp);
}
function renderPoses() {
  const host = $("poseList");
  if (!host) return;
  if (!poses.length) {
    host.innerHTML = `<div class="hint" style="margin:4px 0">还没有记录：点“记录当前位姿”，或完成一次标定保存。</div>`;
    return;
  }
  host.innerHTML = poses.map((p, i) => `
    <div class="prow">
      <span class="pl">#${i + 1} ${poseStamp(p.t)} ${esc(p.label)}</span>
      <span class="pv">底座 ${p.base}° / 夹爪 ${p.grip}° / Z ${p.z}</span>
      <button class="ghost" data-pose="${i}" data-pact="goto">去</button>
      <button class="ghost" data-pose="${i}" data-pact="del">删</button>
    </div>`).join("");
}
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function waitLift(target, timeout = 8000) {
  const t0 = performance.now();
  while (performance.now() - t0 < timeout) {
    const s = await api("/api/status");
    if (s && s.zpos !== undefined && !s.zmove &&
        Math.abs(s.zpos - target) <= 30) return true;
    await sleep(100);
  }
  return false;
}
async function gotoPose(p) {
  const cur = Math.round((S.comp && S.comp.zpos) || 0);
  const srv = (S.status && S.status.srv) || [];
  const baseCur = Math.round(srv[0] !== undefined ? srv[0] : 90);
  const baseWait = Math.abs(p.base - baseCur) * 35 + 700;
  const dz = p.z - cur;
  if (dz > 0) {
    const r = await api(`/api/lift_to?z=${p.z}`);
    if (!r.ok || !await waitLift(p.z)) {
      $("compMsg").textContent = "前往失败：Z 未升到位，未转底座";
      return;
    }
    await api(`/api/servo?ch=0&a=${p.base}`);
    await sleep(baseWait);
  } else {
    await api(`/api/servo?ch=0&a=${p.base}`);
    await sleep(baseWait);
    if (dz < 0) await api(`/api/lift_to?z=${p.z}`);
  }
  await api(`/api/servo?ch=8&a=${p.grip}`);
  $("compMsg").textContent = `已前往位姿：${p.label}`;
}
function manualServo(ch, id) {
  if ($(id).value === "") {
    $("compMsg").textContent = "请先填入目标角度";
    return;
  }
  const a = Math.round(+$(id).value);
  if (!Number.isFinite(a) || a < 0 || a > 180) {
    $("compMsg").textContent = "角度必须是 0~180";
    return;
  }
  api(`/api/servo?ch=${ch}&a=${a}`).then(j => {
    $("compMsg").textContent = j.ok ? `CH${ch} 正在转到 ${a}°` : (j.msg || "舵机命令失败");
  });
}
$("manBaseGo").onclick = () => manualServo(0, "manBase");
$("manGripGo").onclick = () => manualServo(8, "manGrip");
$("manZUp").onclick = () => {
  const n = Math.abs(Math.round(+$("manZStep").value)) || 500;
  api(`/api/lift_step?steps=${n}`).then(j => {
    $("compMsg").textContent = j.ok ? `升降上升 ${n} 步` : (j.msg || "升降命令失败");
  });
};
$("manZDown").onclick = () => {
  const n = Math.abs(Math.round(+$("manZStep").value)) || 500;
  api(`/api/lift_step?steps=${-n}`).then(j => {
    $("compMsg").textContent = j.ok ? `升降下降 ${n} 步` : (j.msg || "升降命令失败");
  });
};
$("poseRecord").onclick = () => {
  const label = $("poseLabel").value.trim();
  recordPose(label);
  $("poseLabel").value = "";
  $("compMsg").textContent = "已记录当前位姿";
};
$("poseLabel").addEventListener("keydown", ev => {
  if (ev.key === "Enter") {
    ev.preventDefault();
    $("poseRecord").click();
  }
});
$("poseClear").onclick = () => {
  if (!poses.length) return;
  if (!window.confirm("清空全部位姿记录？")) return;
  poses = [];
  savePoses();
  renderPoses();
  if (S.comp) renderParams(S.comp);
};
$("poseList").addEventListener("click", async ev => {
  const b = ev.target.closest("button[data-pose]");
  if (!b) return;
  const idx = +b.dataset.pose;
  const p = poses[idx];
  if (!p) return;
  if (b.dataset.pact === "del") {
    poses.splice(idx, 1);
    savePoses();
    renderPoses();
    if (S.comp) renderParams(S.comp);
  } else {
    await gotoPose(p);
  }
});
$("poseZero").onclick = async () => {
  if (!window.confirm("一键回零：先把 Z 升到最高点，再把底座转到 90°？")) return;
  const cfg = (S.comp && S.comp.cfg) || {};
  const target = cfg.ztrans !== undefined ? cfg.ztrans : 0;
  const cur = Math.round((S.comp && S.comp.zpos) || 0);
  if (cur !== target) {
    const r = await api(`/api/lift_to?z=${target}`);
    if (!r.ok || !await waitLift(target)) {
      $("compMsg").textContent = "回零失败：Z 未到最高点，未转底座（检查升降 EN/限位）";
      return;
    }
  }
  const b = await api("/api/servo?ch=0&a=90");
  $("compMsg").textContent = b.ok
    ? "已回零：Z 最高点、底座 90°"
    : "Z 已到最高，但底座 90° 命令失败";
  if (b.ok) {
    await sleep(150);   /* 等 50ms 状态轮询刷新到底座目标角 */
    recordPose("一键回零");
  }
};
renderPoses();

/* 一键到已保存的 Z 工位（手动/标定不受软限位阻挡） */
const Z_GOTO_LABELS = {
  ztrans: "工位上", zpick: "工位下", ztray: "工位中", zplace: "靶区放置",
};
async function gotoZ(key) {
  const cfg = (S.comp && S.comp.cfg) || {};
  const say = t => { $("compMsg").textContent = t; $("calibMsg").textContent = t; };
  if (cfg[key] === undefined) {
    say("该工位尚未标定");
    return;
  }
  const target = Math.round(cfg[key]);
  const cur = Math.round((S.comp && S.comp.zpos) || 0);
  const label = Z_GOTO_LABELS[key] || key;
  /* 工位下/中必须低于工位上；否则就是标定值录错了，不要盲目“往上跑”。
     靶区放置允许等于工位上，但不能高于。 */
  if (cfg.ztrans !== undefined) {
    if ((key === "zpick" || key === "ztray") && target >= cfg.ztrans) {
      say(`${label} Z=${target} 没有低于工位上 ${cfg.ztrans}，` +
          `请先到该工位重新“确定保存”`);
      return;
    }
    if (key === "zplace" && target > cfg.ztrans) {
      say(`靶区放置 Z=${target} 高于工位上 ${cfg.ztrans}，请重新标定`);
      return;
    }
  }
  /* 发送绝对目标 Z：固件按“实际当前位置”算差值，避免网页旧 zpos 导致方向错 */
  const j = await api(`/api/lift_to?z=${target}`);
  say(j.ok
    ? `正在前往${label}：目标 ${target} 步（当前 ${cur}）`
    : (j.msg || "升降命令失败"));
}
document.querySelectorAll("[data-goto-z]").forEach(b => {
  b.onclick = () => gotoZ(b.dataset.gotoZ);
});

/* 参数汇总：把当前已保存的标定值列成可直接照抄的文本 */
function renderParams(j) {
  const c = j.cfg || {};
  const v = k => (c[k] === undefined ? "--" : c[k]);
  const lines = [
    "# 取料装盘标定参数（Z 单位：1/16 微步）",
    `z_transport    = ${v("ztrans")}    # 工位上`,
    `z_ground_pick  = ${v("zpick")}     # 工位下`,
    `z_tray         = ${v("ztray")}     # 工位中`,
    `z_ground_place = ${v("zplace")}    # 靶区放置`,
    `z_min          = ${v("zmin")}`,
    `z_max          = ${v("zmax")}`,
    "",
    `base_pick      = ${v("bpick")}     # 赛道取料位 0°`,
    `base_stow      = ${v("bstow")}     # 收臂位 90°`,
    `tray_angles[0] = ${v("tray0")}     # 物料盘唯一标定槽（三趟只用它）`,
    "",
    `gripper_open    = ${v("gopen")}    # 夹爪张开`,
    `gripper_closed  = ${v("gclose")}   # 夹爪夹紧`,
    `gripper_min_deg = ${v("gzmin")}    # 闭爪零位`,
    "",
    `source_side_mm = ${v("sside")}   # 巡线后向右 mm`,
    `source_forward_mm = ${v("sfwd")}  # 向右后前进 mm`,
    `source_step_mm  = ${v("sstep")}    # 三趟源站间距 mm（正=前进）`,
    `source_enter_mm = ${v("senter")}   # 源站第一件前进 mm（sside/sfwd 为 0 时用）`,
    `target_enter_mm = ${v("tenter")}   # 靶区第一件前进 mm`,
    `target_step_mm  = ${v("tstep")}    # 靶区圆环间距 mm`,
    `station_ignore_mm = ${v("signore")} # 旧字段；回零后改为固定盲走 2s`,
    "",
    `material_target_cx = ${v("mcx")}  material_target_cy = ${v("mcy")}`,
    `vision_tolerance_px = ${v("tol")}  vision_min_confidence = ${v("minconf")}`,
    `vision_x_sign = ${v("xsign")}  vision_y_sign = ${v("ysign")}`,
    `align_speed_sps = ${v("asps")}`,
    "",
    `base_settle_ms = ${v("bms")}  gripper_settle_ms = ${v("gms")}  lift_speed_sps = ${v("lsps")}`,
    `station.min_black = ${v("sblack")}  confirm_frames = ${v("sconfirm")}`,
    `station.clear_max_black = ${v("sclear")}  rearm_frames = ${v("srearm")}  min_interval_ms = ${v("sinterval")}`,
  ];
  const st = S.status || {};
  const srv = st.srv || [];
  lines.push("", "# 当前位姿（底座° / 夹爪° / Z 微步）");
  lines.push(`base=${srv[0] !== undefined ? Math.round(srv[0]) : "--"} ` +
             `grip=${srv[2] !== undefined ? Math.round(srv[2]) : "--"} z=${j.zpos}`);
  if (poses.length) {
    lines.push("", "# 位姿记录（底座° / 夹爪° / Z 微步）");
    poses.forEach((p, i) => {
      lines.push(`${i + 1}. ${p.label}  base=${p.base} grip=${p.grip} z=${p.z}`);
    });
  }
  const text = lines.join("\n");
  if ($("paramDump").textContent !== text) {
    $("paramDump").textContent = text;
  }
  $("paramState").textContent = j.cfgok ? "已确认" : "未确认";
  $("paramState").className = "badge " + (j.cfgok ? "ok" : "warn");
}

$("paramCopy").onclick = async () => {
  const text = $("paramDump").textContent;
  try {
    if (navigator.clipboard && window.isSecureContext) {
      await navigator.clipboard.writeText(text);
    } else {
      const ta = document.createElement("textarea");
      ta.value = text;
      ta.style.position = "fixed";
      ta.style.opacity = "0";
      document.body.appendChild(ta);
      ta.select();
      document.execCommand("copy");
      ta.remove();
    }
    $("paramCopy").textContent = "✔ 已复制";
    setTimeout(() => { $("paramCopy").textContent = "📋 复制全部参数"; }, 1500);
  } catch (e) {
    $("paramCopy").textContent = "复制失败，请手动选择文本";
  }
};

/* 参数汇总文本（key = value，带 # 注释/中文）→ cfg 键；兼容直接复制粘贴。 */
const DUMP_KEYS = {
  z_transport: "ztrans", z_ground_pick: "zpick", z_tray: "ztray",
  z_ground_place: "zplace", z_min: "zmin", z_max: "zmax",
  base_pick: "bpick", base_stow: "bstow", base_tray: "btray", base_place: "bplace",
  gripper_open: "gopen", gripper_closed: "gclose", gripper_min_deg: "gzmin",
  source_side_mm: "sside", source_forward_mm: "sfwd",
  source_step_mm: "sstep", source_enter_mm: "senter", source_exit_mm: "sexit",
  target_enter_mm: "tenter", target_step_mm: "tstep",
  station_ignore_mm: "signore",
  material_target_cx: "mcx", material_target_cy: "mcy",
  ring_target_cx: "rcx", ring_target_cy: "rcy",
  vision_tolerance_px: "tol", vision_min_confidence: "minconf",
  vision_x_sign: "xsign", vision_y_sign: "ysign",
  align_speed_sps: "asps", align_nudge_mm: "nudge", max_align_iterations: "maxiter",
  base_settle_ms: "bms", gripper_settle_ms: "gms", lift_speed_sps: "lsps",
  "station.min_black": "sblack", "station.confirm_frames": "sconfirm",
  "station.clear_max_black": "sclear", "station.rearm_frames": "srearm",
  "station.min_interval_ms": "sinterval",
  /* 参数汇总里同一行后半段会省略 station. 前缀，这里一并兼容 */
  min_black: "sblack", confirm_frames: "sconfirm", clear_max_black: "sclear",
  rearm_frames: "srearm", min_interval_ms: "sinterval",
  tray_speed_angle: "tspeed", tray_index_ms: "tms", tray_soft_ms: "tsoft",
  tray_vision_speed: "tvspd", tray_vision_ms60: "tvms60",
  tray_vision_step_ms: "tvstepms", tray_vision_enable: "tvis",
  tray_target_cx: "tcx", tray_target_cy: "tcy", tray_tolerance_px: "ttol",
  tray_step_ms: "tstepms", tray_max_steps: "tmax", tray_dir_sign: "tdir",
};
function parseParamDump(text) {
  const cfg = {};
  const re = /([A-Za-z_][A-Za-z0-9_.]*)\s*(?:\[(\d+)\])?\s*=\s*(-?\d+(?:\.\d+)?)/g;
  let m;
  while ((m = re.exec(text)) !== null) {
    const name = m[1];
    const idx = m[2];
    const value = Number(m[3]);
    if (!Number.isFinite(value)) continue;
    let key = null;
    /* 兼容旧参数文本：source_forward_steps 是微步，换算成 mm
       （3200 微步/圈 ÷ π×80mm ≈ 12.732 微步/mm） */
    if (name === "source_forward_steps") {
      cfg.sfwd = Math.round(value / 12.732);
      continue;
    }
    if (name === "tray_angles" && idx !== undefined) {
      key = "tray" + idx;
    } else if (Object.prototype.hasOwnProperty.call(DUMP_KEYS, name)) {
      key = DUMP_KEYS[name];
    }
    if (key) cfg[key] = value;
  }
  return Object.keys(cfg).length ? { cfg } : null;
}

$("calibArrayApply").onclick = async () => {
  if (S.comp && S.comp.running) {
    $("calibArrayMsg").textContent = "自动流程运行中，不能应用标定文本";
    return;
  }
  const raw = $("calibArrayIn").value.trim();
  if (!raw) {
    $("calibArrayMsg").textContent = "请先粘贴上方“参数汇总”的文本";
    return;
  }
  let parsed = null;
  try {
    parsed = JSON.parse(raw);
  } catch (e) {
    parsed = parseParamDump(raw);
  }
  if (!parsed) {
    $("calibArrayMsg").textContent =
      "无法识别：请粘贴上方“参数汇总”的整段文本（key = value）";
    return;
  }
  const cfg = (parsed && parsed.cfg) ? parsed.cfg : parsed;
  if (!cfg || typeof cfg !== "object") {
    $("calibArrayMsg").textContent = "文本里没有识别到配置";
    return;
  }
  const allowed = new Set(Object.keys((S.comp && S.comp.cfg) || {}));
  const params = new URLSearchParams({ confirm: "1" });
  let count = 0;
  Object.keys(cfg).forEach(k => {
    if (k === "confirm" || (allowed.size && !allowed.has(k))) return;
    const v = cfg[k];
    if (typeof v === "number" && Number.isFinite(v)) {
      params.set(k, String(v));
      count++;
    } else if (typeof v === "boolean") {
      params.set(k, v ? "1" : "0");
      count++;
    }
  });
  if (!count) {
    $("calibArrayMsg").textContent = "文本里没有可用的数值字段";
    return;
  }
  $("calibArrayMsg").textContent = "正在应用标定文本…";
  let j = await api("/api/competition/config?" + params.toString());
  if (!j.ok) {
    $("calibArrayMsg").textContent = j.msg || "应用失败";
    return;
  }
  if (Array.isArray(parsed.flip)) {
    const hm = parsed.flip[0] ? 1 : 0;
    const vm = parsed.flip[1] ? 1 : 0;
    await api(`/api/k230?hm=${hm}&vm=${vm}`);
  }
  const tuned = await api("/settings?save=1");
  const zWarn =
    (cfg.zpick !== undefined && cfg.ztrans !== undefined &&
     cfg.zpick >= cfg.ztrans) ||
    (cfg.ztray !== undefined && cfg.ztrans !== undefined &&
     cfg.ztray >= cfg.ztrans)
      ? "；注意：工位下/中没有低于工位上，请重新标定"
      : "";
  $("calibArrayMsg").textContent = "标定已应用并写入 Flash" + zWarn +
    (tuned.ok ? "" : "（调参保存失败）") + "；Z 零点请按当前姿态重设";
  S.cfgEditing = false;
  await pollComp();
};

function renderComp(j) {
  S.comp = j;
  if (S.lastState !== undefined && S.lastState !== j.state) {
    logMsg(`比赛状态 ${S.lastState} → ${j.state}`,
           j.error !== "NONE" ? "bad" : (j.state === "DEBUG_PAUSE" ? "warn" : ""));
  }
  S.lastState = j.state;
  if (j.error !== "NONE" && j.error !== S.lastError) {
    logMsg("故障：" + j.error, "bad");
  }
  S.lastError = j.error;
  const paused = j.state === "DEBUG_PAUSE";
  $("compState").textContent = j.state;
  $("compState").className = "badge " + (paused ? "warn" : (j.error !== "NONE" ? "bad" : (j.running ? "ok" : "")));
  const pauseBanner = $("compPauseBanner");
  pauseBanner.style.display = paused ? "block" : "none";
  pauseBanner.textContent = j.cross
    ? "正在跨线，请稍候…"
    : (j.dmode
        ? "人工调试：可手动遥控/盲走，先点“开启 K230 识别”对准，再点“执行抓取”"
        : "站点触发：人工对位后点“执行抓取”｜可用方向键、升降和舵机");
  $("compExecute").textContent = "▶ 执行抓取";
  $("compExecute").disabled = !paused || !!j.cross;
  $("compResume").disabled = !paused || !!j.cross;
  const seconds = Math.max(0, j.run_ms / 1000).toFixed(1);
  /* place_batch>0 表示最近一次是摆放流程；batch 是抓取目标数 */
  const placeMode = (j.place_batch || 0) > 0;
  const pickTotal = j.batch || 3;
  const total = placeMode ? j.place_batch : pickTotal;
  const done = placeMode ? (j.placed || 0) : (j.picked || 0);
  /* batch=0 且 place_batch=0：competition_start 的三趟完整流程 */
  const lapFlow = !j.batch && !j.place_batch && !j.dmode;
  const countText = lapFlow
    ? `已装 ${j.picked || 0}/3 · 已放 ${j.placed || 0}/3`
    : `${placeMode ? "已放" : "已装"} ${done}/${total}`;
  $("compInfo").textContent = `${countText} · 运行 ${seconds}s · Z=${j.zpos} 步` +
    ` | 初始化：Z ${j.zok ? "有效" : "无效"}` +
    ` / 标定 ${j.cfgok ? "已确认" : "未确认"} | 故障：${j.error}`;

  /* 抓取 / 摆放进度 */
  let progressText = "";
  if (j.running) {
    const n = Math.min(done + 1, total);
    if (placeMode) {
      const step = (j.cfg && j.cfg.sstep) || 0;
      if (j.state === "PLACE_READY") {
        progressText = "机械臂正在转到 0°（夹爪张开 / Z 工位上）…";
      } else if (j.state === "TARGET_IDENTIFY") {
        progressText = `K230 识别圆环中…（第 ${n}/${total} 件）`;
      } else if (j.state === "TARGET_ALIGN") {
        progressText = `圆环视觉对位中…（第 ${n}/${total} 件）`;
      } else if (j.state === "BLIND_MOVE") {
        progressText = `保持 0°/工位上，${step >= 0 ? "前进" : "后退"}` +
          ` 盲走 ${Math.abs(step)} mm → 识别下一个圆环（第 ${n}/${total} 件）`;
      } else if (j.state === "PLACE_ONE") {
        progressText = `正在摆放第 ${n}/${total} 件（托盘 → 0° 地面）`;
      } else if (j.state === "PLACE_STOW") {
        progressText = "摆放完成，机械臂回零位（底座 90°）…";
      }
    } else {
      const step = (j.cfg && j.cfg.sstep) || 0;
      const lapNo = Math.min((j.placed || 0) + 1, 3);
      if (lapFlow) {
        if (j.state === "ARM_STOW") {
          progressText = `第 ${lapNo}/3 趟：收臂准备出发…`;
        } else if (j.state === "SOURCE_TRAVEL" || j.state === "SOURCE_BRAKE") {
          progressText = `第 ${lapNo}/3 趟：循迹前往源站…`;
        } else if (j.state === "SOURCE_PREP" || j.state === "SOURCE_IDENTIFY" ||
                   j.state === "SOURCE_ALIGN" || j.state === "SOURCE_PICK_LOAD") {
          progressText = `第 ${lapNo}/3 趟：源站取第 ${lapNo} 件 · ${j.state}`;
        } else if (j.state === "BLIND_MOVE") {
          const carrying = (j.picked || 0) > (j.placed || 0);
          progressText = `第 ${lapNo}/3 趟：` +
            (carrying ? "盲走到靶区圆环 / 回零脱离…" : "盲走到物料 / 回零脱离…");
        } else if (j.state === "BLIND_FORWARD") {
          progressText = `第 ${lapNo}/3 趟：70/70 后盲走 2 秒（不看横线），` +
            "随后自动恢复循迹…";
        } else if (j.state === "IGNORE_LINES") {
          progressText = `第 ${lapNo}/3 趟：左/前 70mm 脱离（旧状态）…`;
        } else if (j.state === "TARGET_TRAVEL" || j.state === "TARGET_BRAKE") {
          progressText = `第 ${lapNo}/3 趟：循迹前往靶区…`;
        } else if (j.state === "TARGET_IDENTIFY") {
          progressText = `第 ${lapNo}/3 趟：K230 识别圆环…`;
        } else if (j.state === "TARGET_ALIGN") {
          progressText = `第 ${lapNo}/3 趟：圆环视觉对位…`;
        } else if (j.state === "TARGET_SELECT" || j.state === "TARGET_PLACE") {
          progressText = `第 ${lapNo}/3 趟：从托盘取料放到地面…`;
        } else if (j.state === "RETURN_HOME") {
          progressText = "第 3 趟完成：倒车越过停车点，寻找第一条横线；" +
            "找到后原地后退 90mm 停车（不抓料）…";
        }
      } else if (j.state === "BLIND_MOVE") {
        progressText = `盲走步进 ${Math.abs(step)} mm（${step >= 0 ? "前进" : "后退"}）` +
          ` → 准备第 ${n}/${pickTotal} 个物料`;
      } else if (j.state === "ARM_STOW" || j.state === "SOURCE_PREP" ||
                 j.state === "SOURCE_IDENTIFY" || j.state === "SOURCE_ALIGN" ||
                 j.state === "SOURCE_PICK_LOAD") {
        progressText = `当前抓取第 ${n}/${pickTotal} 个物料 · ${j.state}`;
      }
    }
  }
  $("compProgress").textContent = progressText;

  $("modeComp").classList.toggle("active", !j.dmode);
  $("modeDebug").classList.toggle("active", !!j.dmode);
  $("modeComp").disabled = !!j.running;
  $("modeDebug").disabled = !!j.running;
  const odom = j.odom || { x: 0, y: 0 };
  $("odomInfo").textContent = `里程：X ${Math.round(odom.x)} mm / Y ${Math.round(odom.y)} mm` +
    `（${j.dmode ? "调试：横线处清零后手动盲走，把 Y 填进标定" : "比赛模式"}）`;
  const linkOk = !!(j.link && j.link.online);
  setTile("tileK230", linkOk ? `在线 · ${j.link.mode}` : "离线",
          linkOk ? "ok" : "bad");
  setTile("tileComp", j.state + (j.running ? ` · ${done}/${total}` : ""),
          paused ? "warn" : (j.error !== "NONE" ? "bad" : (j.running ? "ok" : "")));
  setTile("tileOdom", `X ${Math.round(odom.x)} / Y ${Math.round(odom.y)}`, "");
  $("stepCalibInfo").textContent =
    `当前里程 Y：${Math.round(odom.y)} mm（1 号处清零 → 到 2 号 → 点②记录）`;
  refreshCalibDedup();
  $("debugVision").disabled = !j.dbg;

  const aim = j.aim || { dx: 0, dy: 0, mmx: 0, mmy: 0, aligned: 0, tol: 0 };
  let aimText = "物料：未检测到";
  let aimColor = "var(--dim)";
  if (j.vision.detected) {
    const cname = colorNames[j.vision.color] || "未知";
    if (aim.aligned) {
      aimText = `物料：${cname} · 已对准，可以抓取`;
      aimColor = "var(--ok)";
    } else {
      const parts = [];
      if (Math.abs(aim.dx) > aim.tol) {
        parts.push(`${aim.mmx >= 0 ? "向后" : "向前"} ${(Math.abs(aim.mmx) / 10).toFixed(1)} cm`);
      }
      if (Math.abs(aim.dy) > aim.tol) {
        parts.push(`${aim.mmy >= 0 ? "向左" : "向右"} ${(Math.abs(aim.mmy) / 10).toFixed(1)} cm`);
      }
      aimText = `物料：${cname} · 需${parts.join("、")} · 偏差 ${aim.dx},${aim.dy} px`;
      aimColor = "var(--warn)";
    }
  }
  $("aimInfo").textContent = aimText;
  $("aimInfo").style.color = aimColor;

  $("visionInfo").textContent = `K230 ${j.link.online ? "在线" : "离线"} · 模式 ${j.link.mode}/${j.link.ack}` +
    ` · ${j.vision.detected ? (j.vision.stable ? "稳定" : "检测中") : "无目标"}` +
    ` · ${j.vision.detected ? (j.vision.inside ? "准星内" : "准星外") : ""}` +
    ` · ${colorNames[j.vision.color] || "未知"} (${j.vision.cx},${j.vision.cy})` +
    ` · 置信度 ${j.vision.conf}% · 数据年龄 ${j.vision.age}ms`;

  $("compStart").disabled = !!j.running;
  document.querySelectorAll("[data-goto-z]").forEach(b => {
    b.disabled = !!j.running;
  });
  $("compStart").textContent = j.dmode
    ? "▶ 启动旧逐站流程（调试）"
    : "▶ 启动完整比赛（三趟）";
  $("pickOnce").disabled = !!j.running;
  $("pickTwo").disabled = !!j.running;
  $("placeStart").disabled = !!j.running;
  $("applyCalib").disabled = !!j.running;
  $("zZero").disabled = !!j.running;
  $("zSetMin").disabled = !!j.running;
  $("zSetMax").disabled = !!j.running;
  $("zReset").disabled = !!j.running;
  $("gripReset").disabled = !!j.running;
  const zBad = (j.cfg.zpick >= j.cfg.ztrans || j.cfg.ztray >= j.cfg.ztrans);
  $("zLimInfo").textContent =
    `升降限位：工位下 ${j.cfg.zmin} / 工位上 ${j.cfg.zmax} 步 · 当前 ${j.zpos} 步 ` +
    `| 动作：工位下 ${j.cfg.zpick} / 工位中 ${j.cfg.ztray} / 工位上 ${j.cfg.ztrans}` +
    (zBad ? " ⚠ 工位下/中未低于工位上，请重新标定" : "");
  $("zLimInfo").style.color = zBad ? "var(--warn)" : "var(--dim)";
  if (!S.cfgEditing) {
    cfgElements.forEach(el => {
      if (document.activeElement !== el &&
          Object.prototype.hasOwnProperty.call(j.cfg, el.dataset.cfg)) {
        el.value = j.cfg[el.dataset.cfg];
      }
    });
  }
  /* 流程标定页的实时值 */
  document.querySelectorAll("[data-cv]").forEach(el => {
    el.textContent = calibFmt(el.dataset.cv, j.cfg[el.dataset.cv]);
  });
  document.querySelectorAll("input[data-angle]").forEach(el => {
    const v = j.cfg[el.dataset.angle];
    if (v !== undefined && document.activeElement !== el) {
      el.placeholder = `${Math.round(v)}°`;
    }
  });

  /* 夹爪方向指示 + 零位下限 */
  const gopen = j.cfg.gopen, gclose = j.cfg.gclose, gzmin = j.cfg.gzmin;
  let dirText;
  if (gopen > gclose) {
    dirText = "闭合方向：← 角度减小";
  } else if (gopen < gclose) {
    dirText = "闭合方向：→ 角度增大";
  } else {
    dirText = "闭合方向：标定异常（张开=夹紧）";
  }
  $("gripDir").textContent =
    `${dirText} · 张开 ${gopen}° / 夹紧 ${gclose}° · 零位下限 ${gzmin}°`;
  const s8 = $("s8");
  s8.min = gzmin;   /* 滑块不允许低于闭爪零位 */
  if (+s8.value < gzmin) s8.value = gzmin;

  const srv = (S.status && S.status.srv) || [];
  $("poseNowLine").textContent =
    `当前：底座 ${srv[0] !== undefined ? Math.round(srv[0]) : "--"}° · ` +
    `夹爪 ${srv[2] !== undefined ? Math.round(srv[2]) : "--"}° · Z ${j.zpos} 步`;
  if (srv[0] !== undefined) $("manBase").placeholder = `${Math.round(srv[0])}°`;
  if (srv[2] !== undefined) $("manGrip").placeholder = `${Math.round(srv[2])}°`;
  const fl = j.flip || { hm: 0, vm: 0 };
  $("k230FlipState").textContent =
    `K230 翻转：左右 ${fl.hm ? "开" : "关"} · 上下 ${fl.vm ? "开" : "关"}`;

  renderParams(j);
  syncQuick();
}

async function pollComp() {
  if (S.compPolling) return;
  S.compPolling = true;
  try {
    const r = await fetch("/api/competition", { cache: "no-store" });
    if (!r.ok) throw new Error("http " + r.status);
    renderComp(await r.json());
  } catch (e) {
    $("compState").textContent = "状态离线";
    $("compState").className = "badge bad";
  } finally {
    S.compPolling = false;
  }
}

poll();
setInterval(poll, 50);
pollComp();
setInterval(pollComp, 200);
</script>
</body>
</html>
)rawliteral";
