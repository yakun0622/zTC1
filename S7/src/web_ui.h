#pragma once
#include <pgmspace.h>

static const char WEB_UI_HTML[] PROGMEM = R"rawliteral(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta name="apple-mobile-web-app-capable" content="yes">
<title>斐讯 S7 体脂秤</title>
<style>
:root{
  --bg:#f1f5f9;--card:#ffffff;--text:#0f172a;--muted:#64748b;--border:#e2e8f0;
  --primary:#2563eb;--primary-soft:rgba(37,99,235,.12);--ok:#10b981;--ok-soft:rgba(16,185,129,.14);
  --danger:#ef4444;--danger-soft:rgba(239,68,68,.12);--warn:#f59e0b;--warn-soft:rgba(245,158,11,.15);
  --radius:14px;--shadow:0 1px 3px rgba(15,23,42,.06),0 4px 12px rgba(15,23,42,.04);
}
@media(prefers-color-scheme:dark){
  :root:not([data-theme="light"]){
    --bg:#0b1120;--card:#111827;--text:#f8fafc;--muted:#94a3b8;--border:#1f2937;
    --primary:#3b82f6;--primary-soft:rgba(59,130,246,.18);--ok:#34d399;--ok-soft:rgba(52,211,153,.16);
    --danger:#f87171;--danger-soft:rgba(248,113,113,.16);--warn:#fbbf24;--warn-soft:rgba(251,191,36,.18);
    --shadow:0 2px 10px rgba(0,0,0,.35);
  }
}
:root[data-theme="dark"]{
  --bg:#0b1120;--card:#111827;--text:#f8fafc;--muted:#94a3b8;--border:#1f2937;
  --primary:#3b82f6;--primary-soft:rgba(59,130,246,.18);--ok:#34d399;--ok-soft:rgba(52,211,153,.16);
  --danger:#f87171;--danger-soft:rgba(248,113,113,.16);--warn:#fbbf24;--warn-soft:rgba(251,191,36,.18);
  --shadow:0 2px 10px rgba(0,0,0,.35);
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"PingFang SC","Microsoft YaHei",sans-serif;background:var(--bg);color:var(--text);line-height:1.5;padding-bottom:78px}
.wrap{max-width:1120px;margin:0 auto;padding:12px 14px}
header{position:sticky;top:0;z-index:20;background:var(--card);border-bottom:1px solid var(--border);backdrop-filter:blur(10px)}
.hdr{max-width:1120px;margin:0 auto;padding:10px 14px;display:flex;align-items:center;justify-content:space-between;gap:10px}
.brand{display:flex;align-items:center;gap:8px;min-width:0}
.brand h1{margin:0;font-size:17px;font-weight:700;white-space:nowrap}
.topnav{display:none;align-items:center;gap:4px;background:var(--bg);padding:4px;border-radius:11px;border:1px solid var(--border)}
.topnav button{border:none;background:transparent;color:var(--muted);padding:6px 14px;border-radius:8px;font-size:13px;font-weight:600;cursor:pointer;transition:.15s}
.topnav button:hover{color:var(--text)}
.topnav button.active{background:var(--card);color:var(--primary);box-shadow:0 1px 3px rgba(0,0,0,.08)}
.badges{display:flex;align-items:center;gap:6px;flex-shrink:0}
.badge{display:inline-flex;align-items:center;gap:5px;font-size:11px;font-weight:600;padding:3px 8px;border-radius:99px;background:var(--bg);color:var(--muted);border:1px solid var(--border)}
.badge.ok{background:var(--ok-soft);color:var(--ok);border-color:transparent}
.badge.warn{background:var(--warn-soft);color:var(--warn);border-color:transparent}
.dot{width:7px;height:7px;border-radius:50%;background:currentColor}
.icon-btn{background:transparent;border:1px solid var(--border);color:var(--text);width:32px;height:32px;border-radius:9px;display:inline-flex;align-items:center;justify-content:center;cursor:pointer;font-size:15px}
.card{background:var(--card);border:1px solid var(--border);border-radius:var(--radius);padding:14px;box-shadow:var(--shadow);margin-bottom:12px}
.card-hd{display:flex;align-items:center;justify-content:space-between;margin-bottom:10px;gap:8px}
.card-hd h2{margin:0;font-size:15px;font-weight:700}
.cols2,.cols-hero{display:grid;grid-template-columns:1fr;gap:12px}
.cols2>.card,.cols-hero>.card{margin-bottom:0}
.hero{display:flex;align-items:center;justify-content:space-between;gap:14px;flex-wrap:wrap}
.hero-w{font-size:44px;font-weight:800;letter-spacing:-1px;line-height:1.1}
.hero-w small{font-size:16px;font-weight:600;color:var(--muted);margin-left:4px}
.hero-meta{display:flex;align-items:center;gap:8px;flex-wrap:wrap;margin-top:6px}
.metrics{display:grid;grid-template-columns:repeat(2,1fr);gap:10px;margin-bottom:12px}
@media(min-width:540px){.metrics{grid-template-columns:repeat(4,1fr)}}
.metric{background:var(--card);border:1px solid var(--border);border-radius:var(--radius);padding:12px 14px;box-shadow:var(--shadow)}
.metric .lbl{font-size:12px;color:var(--muted);display:flex;align-items:center;justify-content:space-between}
.metric .val{font-size:22px;font-weight:700;margin-top:4px}
.metric .val small{font-size:12px;font-weight:500;color:var(--muted);margin-left:2px}
.btn{border:none;border-radius:10px;padding:8px 14px;font-size:13px;font-weight:600;cursor:pointer;display:inline-flex;align-items:center;justify-content:center;gap:5px;transition:opacity .15s,transform .1s}
.btn:active{transform:scale(.97)}
.btn:disabled{opacity:.5;cursor:not-allowed}
.btn-primary{background:var(--primary);color:#fff}
.btn-soft{background:var(--primary-soft);color:var(--primary)}
.btn-ghost{background:var(--bg);color:var(--text);border:1px solid var(--border)}
.btn-danger{background:var(--danger-soft);color:var(--danger)}
.btn-sm{padding:6px 10px;font-size:12px;border-radius:8px}
.page{display:none}.page.active{display:block}
.field{margin-bottom:11px}
.field label{display:block;font-size:12px;font-weight:600;color:var(--muted);margin-bottom:4px}
.input,select{width:100%;padding:9px 11px;border-radius:10px;border:1px solid var(--border);background:var(--bg);color:var(--text);font-size:14px;outline:none}
.input:focus,select:focus{border-color:var(--primary)}
.row2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.row3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
.sw{position:relative;display:inline-block;width:46px;height:26px;flex-shrink:0}
.sw input{opacity:0;width:0;height:0}
.slider{position:absolute;inset:0;background:#cbd5e1;border-radius:99px;transition:.2s;cursor:pointer}
.slider:before{content:"";position:absolute;height:20px;width:20px;left:3px;bottom:3px;background:#fff;border-radius:50%;transition:.2s;box-shadow:0 1px 3px rgba(0,0,0,.25)}
.sw input:checked+.slider{background:var(--ok)}
.sw input:checked+.slider:before{transform:translateX(20px)}
.kv{display:flex;justify-content:space-between;align-items:center;padding:8px 0;border-bottom:1px solid var(--border);font-size:13px;gap:8px}
.kv:last-child{border-bottom:none}
.kv .k{color:var(--muted)}
.kv .v{font-weight:600;font-family:ui-monospace,SFMono-Regular,Menlo,monospace}
.u-item{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:11px;border:1.5px solid var(--border);border-radius:12px;margin-bottom:8px;background:var(--bg)}
.u-item.cur{border-color:var(--primary);background:var(--primary-soft)}
.u-name{font-size:14px;font-weight:700;display:flex;align-items:center;gap:6px}
.u-sub{font-size:12px;color:var(--muted);margin-top:2px}
.u-acts{display:flex;gap:6px;flex-shrink:0}
.h-row{display:flex;align-items:center;justify-content:space-between;padding:8px 0;border-bottom:1px solid var(--border);font-size:13px;gap:8px}
.h-row:last-child{border-bottom:none}
.empty{text-align:center;color:var(--muted);font-size:13px;padding:18px 0}
.note{background:var(--warn-soft);color:var(--warn);border-radius:10px;padding:9px 12px;font-size:13px;font-weight:600;margin-bottom:12px;display:none}
pre.log{background:var(--bg);border-radius:10px;padding:10px;font-size:11px;max-height:260px;overflow:auto;white-space:pre-wrap;word-break:break-all;margin:0;color:var(--muted)}
.prog{height:8px;background:var(--bg);border-radius:99px;overflow:hidden;margin-top:10px}
.prog-bar{height:100%;width:0;background:var(--primary);transition:width .25s}
.pw-wrap{position:relative}.pw-wrap .pw-eye{position:absolute;right:8px;top:50%;transform:translateY(-50%);background:none;border:none;color:var(--muted);cursor:pointer;font-size:13px}
nav.tabbar{position:fixed;bottom:0;left:0;right:0;z-index:30;background:var(--card);border-top:1px solid var(--border);display:grid;grid-template-columns:repeat(4,1fr);padding:6px 0 max(6px,env(safe-area-inset-bottom))}
nav.tabbar button{background:none;border:none;color:var(--muted);display:flex;flex-direction:column;align-items:center;gap:2px;font-size:11px;font-weight:600;cursor:pointer;padding:4px 0}
nav.tabbar button.active{color:var(--primary)}
nav.tabbar svg{width:21px;height:21px;fill:currentColor}
.toast{position:fixed;left:50%;bottom:84px;transform:translateX(-50%) translateY(16px);background:#0f172a;color:#fff;padding:9px 16px;border-radius:99px;font-size:13px;font-weight:500;opacity:0;pointer-events:none;transition:.25s;z-index:50;white-space:nowrap;box-shadow:0 6px 20px rgba(0,0,0,.25)}
.toast.show{opacity:1;transform:translateX(-50%) translateY(0)}
@media(min-width:768px){
  body{padding-bottom:28px}
  .wrap{padding:20px 24px}
  .hdr{padding:12px 24px}
  .topnav{display:flex}
  nav.tabbar{display:none}
  .toast{bottom:28px}
  .cols2{grid-template-columns:1fr 1fr;gap:16px;align-items:start}
  .span2{grid-column:1 / -1}
  .card{padding:18px;margin-bottom:16px}
  .metrics{gap:14px;margin-bottom:16px}
}
@media(min-width:920px){
  .cols-hero{grid-template-columns:1.6fr 1fr;gap:16px;align-items:stretch}
}
</style>
</head>
<body>
<header>
  <div class="hdr">
    <div class="brand">
      <h1>斐讯 S7 体脂秤</h1>
      <span class="badge" id="ver_badge">v1.1.1</span>
    </div>
    <nav class="topnav">
      <button class="active" onclick="goTab(1)">测量</button>
      <button onclick="goTab(2)">用户</button>
      <button onclick="goTab(3)">设置</button>
      <button onclick="goTab(4)">系统</button>
    </nav>
    <div class="badges">
      <span class="badge" id="b_wifi"><span class="dot"></span>WiFi</span>
      <span class="badge" id="b_mqtt"><span class="dot"></span>MQTT</span>
      <button class="icon-btn" id="theme_btn" title="切换深色/浅色">◐</button>
    </div>
  </div>
</header>

<div class="wrap">
  <!-- PAGE 1: MEASURE -->
  <section id="p1" class="page active">
    <div class="note" id="stab_note">请保持静止，正在等待体重稳定并测量体脂…</div>
    <div class="cols-hero" style="margin-bottom:14px">
      <div class="card">
        <div class="hero">
          <div>
            <div style="font-size:12px;color:var(--muted);font-weight:600">当前体重</div>
            <div class="hero-w"><span id="m_weight">0.00</span><small>kg</small></div>
            <div class="hero-meta">
              <span class="badge ok" id="m_user_badge">用户: -</span>
              <span class="badge" id="m_bmi_tag">BMI -</span>
              <span class="badge" id="b_mcu"><span class="dot"></span>MCU</span>
              <span class="badge" id="b_cs"><span class="dot"></span>CS1258</span>
            </div>
          </div>
          <div style="display:flex;flex-direction:column;gap:8px;min-width:140px">
            <select id="quick_user" onchange="selectUser(this.value)"></select>
            <button class="btn btn-primary btn-sm" onclick="doImpedance()">手动测量阻抗</button>
          </div>
        </div>
      </div>

      <div class="card">
        <div class="card-hd"><h2>快捷开关</h2></div>
        <div class="kv">
          <div><div style="font-weight:600">多用户自动识别</div><div style="font-size:11px;color:var(--muted)">上秤按体重自动匹配成员</div></div>
          <label class="sw"><input type="checkbox" id="sw_auto" checked onchange="toggleAuto(this.checked)"><span class="slider"></span></label>
        </div>
        <div class="kv">
          <div><div style="font-weight:600">脚垫加热</div><div style="font-size:11px;color:var(--muted)">插电可用，到时自动关闭</div></div>
          <label class="sw"><input type="checkbox" id="sw_heat" onchange="toggleHeater(this.checked)"><span class="slider"></span></label>
        </div>
      </div>
    </div>

    <div class="metrics">
      <div class="metric"><div class="lbl">体脂率</div><div class="val"><span id="m_fat">-</span><small>%</small></div></div>
      <div class="metric"><div class="lbl">BMI</div><div class="val"><span id="m_bmi">-</span></div></div>
      <div class="metric"><div class="lbl">肌肉率</div><div class="val"><span id="m_mus">-</span><small>%</small></div></div>
      <div class="metric"><div class="lbl">水分率</div><div class="val"><span id="m_wat">-</span><small>%</small></div></div>
      <div class="metric"><div class="lbl">去脂体重</div><div class="val"><span id="m_ffm">-</span><small>kg</small></div></div>
      <div class="metric"><div class="lbl">基础代谢</div><div class="val"><span id="m_bmr">-</span><small>kcal</small></div></div>
      <div class="metric"><div class="lbl">骨量</div><div class="val"><span id="m_bone">-</span><small>kg</small></div></div>
      <div class="metric"><div class="lbl">身体阻抗</div><div class="val"><span id="m_imp">-</span><small>Ω</small></div></div>
    </div>

    <div class="card">
      <div class="card-hd"><h2>最近称重记录</h2><span class="badge" id="hist_cnt">0 条</span></div>
      <div id="hist_list"><div class="empty">上秤稳定后会自动记录在这里</div></div>
    </div>
  </section>

  <!-- PAGE 2: USERS -->
  <section id="p2" class="page">
    <div class="cols2">
      <div class="card">
        <div class="card-hd"><h2>家庭成员列表</h2><span class="badge" id="u_cnt">0 / 8</span></div>
        <div id="u_list"><div class="empty">暂无成员</div></div>
      </div>

      <div class="card">
        <div class="card-hd"><h2 id="u_form_title">添加成员</h2><button class="btn btn-ghost btn-sm" onclick="resetUserForm()">新建</button></div>
        <input type="hidden" id="u_idx" value="-1">
        <div class="row2">
          <div class="field"><label>姓名 / 昵称</label><input class="input" id="u_name" maxlength="18" placeholder="如 爸爸 / 妈妈"></div>
          <div class="field"><label>性别</label><select id="u_sex"><option value="1">男</option><option value="0">女</option></select></div>
        </div>
        <div class="row3">
          <div class="field"><label>年龄</label><input class="input" id="u_age" type="number" min="10" max="99" value="28"></div>
          <div class="field"><label>身高 (cm)</label><input class="input" id="u_ht" type="number" min="100" max="240" value="175"></div>
          <div class="field"><label>参考体重 (kg)</label><input class="input" id="u_wt" type="number" step="0.1" min="0" max="200" placeholder="可选"></div>
        </div>
        <button class="btn btn-primary" style="width:100%" onclick="saveUser()">保存成员</button>
        <div style="margin-top:14px;padding-top:12px;border-top:1px solid var(--border)">
          <div class="field" style="margin-bottom:0">
            <label>自动识别体重容差 (kg，默认 5.0)</label>
            <div style="display:flex;gap:8px">
              <input class="input" id="u_tol" type="number" step="0.5" min="1" max="20" value="5.0">
              <button class="btn btn-soft" style="flex-shrink:0" onclick="saveTol()">保存容差</button>
            </div>
          </div>
        </div>
      </div>
    </div>
  </section>

  <!-- PAGE 3: SETTINGS -->
  <section id="p3" class="page">
    <div class="cols2">
      <div class="card">
        <div class="card-hd"><h2>Wi-Fi 设置</h2></div>
        <div class="field"><label>SSID</label><input class="input" id="c_ssid" placeholder="Wi-Fi 名称"></div>
        <div class="field"><label>密码</label>
          <div class="pw-wrap"><input class="input" id="c_pass" type="password" placeholder="Wi-Fi 密码"><button class="pw-eye" type="button" onclick="togglePw('c_pass')">显示</button></div>
        </div>
        <button class="btn btn-primary" style="width:100%" onclick="saveNet()">保存并连接 Wi-Fi</button>
      </div>

      <div class="card">
        <div class="card-hd"><h2>MQTT / Home Assistant</h2><span class="badge" id="mq_st">未连接</span></div>
        <div class="row2">
          <div class="field"><label>服务器地址</label><input class="input" id="c_mh" placeholder="192.168.1.100"></div>
          <div class="field"><label>端口</label><input class="input" id="c_mp" type="number" value="1883"></div>
        </div>
        <div class="row2">
          <div class="field"><label>用户名 (可选)</label><input class="input" id="c_mu"></div>
          <div class="field"><label>密码 (可选)</label>
            <div class="pw-wrap"><input class="input" id="c_mw" type="password"><button class="pw-eye" type="button" onclick="togglePw('c_mw')">显示</button></div>
          </div>
        </div>
        <button class="btn btn-primary" style="width:100%" onclick="saveMqtt()">保存 MQTT 配置</button>
      </div>

      <div class="card">
        <div class="card-hd"><h2>加热器与 OTA 密码</h2></div>
        <div class="row2">
          <div class="field"><label>加热器 GPIO (-1禁用, S7为13)</label><input class="input" id="c_hp" type="number" min="-1" max="16" value="13"></div>
          <div class="field"><label>最长加热 (秒)</label><input class="input" id="c_hmax" type="number" min="1" max="600" value="60"></div>
        </div>
        <div class="field"><label>OTA 密码 (可选)</label><input class="input" id="c_op" type="password" placeholder="留空则无需密码"></div>
        <button class="btn btn-soft" style="width:100%" onclick="saveMisc()">保存硬件设置</button>
      </div>

      <div class="card">
        <div class="card-hd"><h2>高级校准 (一般无需修改)</h2></div>
        <div class="row3">
          <div class="field"><label>波特率</label>
            <select id="c_baud"><option>9600</option><option>19200</option><option>38400</option><option>57600</option><option>74880</option><option selected>115200</option></select>
          </div>
          <div class="field"><label>高字节索引</label><input class="input" id="c_whi" type="number" value="0"></div>
          <div class="field"><label>低字节索引</label><input class="input" id="c_wlo" type="number" value="1"></div>
        </div>
        <div class="row2">
          <div class="field"><label>体重除数</label><input class="input" id="c_wdiv" type="number" step="0.01" value="100"></div>
          <div class="field"><label>体重偏移 (kg)</label><input class="input" id="c_woff" type="number" step="0.01" value="0"></div>
        </div>
        <div class="row2">
          <div class="field"><label>阻抗系数</label><input class="input" id="c_zs" type="number" step="0.001" value="1"></div>
          <div class="field"><label>阻抗偏移</label><input class="input" id="c_zo" type="number" step="0.1" value="0"></div>
        </div>
        <button class="btn btn-ghost" style="width:100%" onclick="saveCal()">保存校准参数</button>
      </div>
    </div>
  </section>

  <!-- PAGE 4: SYSTEM -->
  <section id="p4" class="page">
    <div class="cols2">
      <div class="card">
        <div class="card-hd"><h2>设备信息</h2></div>
        <div class="kv"><span class="k">固件版本</span><span class="v" id="i_ver">-</span></div>
        <div class="kv"><span class="k">IP 地址</span><span class="v" id="i_ip">-</span></div>
        <div class="kv"><span class="k">WiFi 信号</span><span class="v" id="i_rssi">-</span></div>
        <div class="kv"><span class="k">可用内存</span><span class="v" id="i_heap">-</span></div>
        <div class="kv"><span class="k">MCU / CS1258</span><span class="v" id="i_hw">-</span></div>
      </div>

      <div class="card">
        <div class="card-hd"><h2>固件升级 (OTA)</h2><span class="badge" id="ota_pct">就绪</span></div>
        <div class="field"><label>选择 S7 固件 (.bin)</label><input class="input" type="file" id="ota_file" accept=".bin"></div>
        <button class="btn btn-primary" id="ota_btn" style="width:100%;margin-bottom:8px" onclick="uploadOta()">上传固件升级</button>
        <div class="prog"><div class="prog-bar" id="ota_bar"></div></div>
        <div style="margin-top:12px;display:flex;gap:8px">
          <button class="btn btn-ghost" style="flex:1" onclick="rebootDev()">重启设备</button>
          <a class="btn btn-ghost" style="flex:1;text-decoration:none" href="/update" target="_blank">经典升级页</a>
        </div>
      </div>

      <div class="card span2">
        <div class="card-hd"><h2>硬件调试日志 (CS1258 / MCU)</h2><button class="btn btn-ghost btn-sm" onclick="loadDebug()">刷新日志</button></div>
        <pre class="log" id="dbg_log">点击刷新加载底层调试信息...</pre>
      </div>
    </div>
  </section>
</div>

<nav class="tabbar">
  <button class="active" onclick="goTab(1)"><svg viewBox="0 0 24 24"><path d="M12 3a9 9 0 1 0 9 9 9 9 0 0 0-9-9zm0 2a7 7 0 0 1 6.71 5H15a3 3 0 0 0-6 0H5.29A7 7 0 0 1 12 5zm0 14a7 7 0 0 1-6.71-5H9a3 3 0 0 0 6 0h3.71A7 7 0 0 1 12 19z"/></svg>测量</button>
  <button onclick="goTab(2)"><svg viewBox="0 0 24 24"><path d="M16 11c1.66 0 2.99-1.34 2.99-3S17.66 5 16 5s-3 1.34-3 3 1.34 3 3 3zm-8 0c1.66 0 2.99-1.34 2.99-3S9.66 5 8 5 5 6.34 5 8s1.34 3 3 3zm0 2c-2.33 0-7 1.17-7 3.5V19h14v-2.5c0-2.33-4.67-3.5-7-3.5zm8 0c-.29 0-.62.02-.97.05 1.16.84 1.97 1.97 1.97 3.45V19h6v-2.5c0-2.33-4.67-3.5-7-3.5z"/></svg>用户</button>
  <button onclick="goTab(3)"><svg viewBox="0 0 24 24"><path d="M1 9l2 2c4.97-4.97 13.03-4.97 18 0l2-2C16.93 2.93 7.08 2.93 1 9zm8 8l3 3 3-3a4.24 4.24 0 0 0-6 0zm-4-4l2 2a7.07 7.07 0 0 1 10 0l2-2C15.14 9.14 8.87 9.14 5 13z"/></svg>设置</button>
  <button onclick="goTab(4)"><svg viewBox="0 0 24 24"><path d="M19.14 12.94c.04-.31.06-.63.06-.94s-.02-.63-.06-.94l2.03-1.58a.5.5 0 0 0 .12-.64l-1.92-3.32a.5.5 0 0 0-.6-.22l-2.39.96a7.1 7.1 0 0 0-1.63-.94l-.36-2.54a.49.49 0 0 0-.49-.42h-3.84a.49.49 0 0 0-.49.42l-.36 2.54a7.1 7.1 0 0 0-1.63.94l-2.39-.96a.5.5 0 0 0-.6.22L2.71 8.84a.5.5 0 0 0 .12.64l2.03 1.58c-.04.31-.06.63-.06.94s.02.63.06.94l-2.03 1.58a.5.5 0 0 0-.12.64l1.92 3.32c.13.22.39.31.6.22l2.39-.96c.5.39 1.05.71 1.63.94l.36 2.54c.04.24.25.42.49.42h3.84c.24 0 .45-.18.49-.42l.36-2.54c.58-.23 1.13-.55 1.63-.94l2.39.96c.22.09.47 0 .6-.22l1.92-3.32a.5.5 0 0 0-.12-.64l-2.03-1.58zM12 15.5A3.5 3.5 0 1 1 15.5 12 3.5 3.5 0 0 1 12 15.5z"/></svg>系统</button>
</nav>
<div class="toast" id="toast"></div>

<script>
const $=id=>document.getElementById(id);
let CFG={users:[],active:0,auto:1,tol:5},OTA_BUSY=false;
function toast(m){const t=$('toast');t.textContent=m;t.classList.add('show');clearTimeout(t._t);t._t=setTimeout(()=>t.classList.remove('show'),2400);}
function esc(s){return String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));}
function togglePw(id){const e=$(id);e.type=e.type==='password'?'text':'password';}
function goTab(n){
  document.querySelectorAll('.page').forEach((p,i)=>p.classList.toggle('active',i+1===n));
  document.querySelectorAll('nav.tabbar button').forEach((b,i)=>b.classList.toggle('active',i+1===n));
  document.querySelectorAll('nav.topnav button').forEach((b,i)=>b.classList.toggle('active',i+1===n));
  if(n===2||n===3)loadConfig();
  if(n===4)loadDebug();
}
function bmiLabel(b){
  if(!b||b<=0)return['BMI -',''];
  if(b<18.5)return['偏瘦','warn'];
  if(b<24)return['正常','ok'];
  if(b<28)return['偏胖','warn'];
  return['肥胖','warn'];
}
function renderUsers(){
  const list=CFG.users||[];
  const en=list.filter(u=>u.enabled);
  $('u_cnt').textContent=en.length+' / 8';
  $('quick_user').innerHTML=en.map(u=>`<option value="${u.idx}">${esc(u.name)}</option>`).join('');
  if(en.some(u=>u.idx===CFG.active))$('quick_user').value=String(CFG.active);
  if(!en.length){$('u_list').innerHTML='<div class="empty">暂无家庭成员，请在右侧添加</div>';return;}
  $('u_list').innerHTML=en.map(u=>{
    const cur=u.idx===CFG.active;
    const wt=u.lastWeight>0?u.lastWeight.toFixed(1)+' kg':'待首次上秤';
    return `<div class="u-item ${cur?'cur':''}">
      <div>
        <div class="u-name">${esc(u.name)} ${cur?'<span class="badge ok">当前</span>':''}</div>
        <div class="u-sub">${u.male?'男':'女'} · ${u.age}岁 · ${Math.round(u.heightM*100)}cm · 参考 ${wt}</div>
      </div>
      <div class="u-acts">
        ${cur?'':`<button class="btn btn-soft btn-sm" onclick="selectUser(${u.idx})">切换</button>`}
        <button class="btn btn-ghost btn-sm" onclick="editUser(${u.idx})">编辑</button>
        ${en.length>1?`<button class="btn btn-danger btn-sm" onclick="delUser(${u.idx})">删</button>`:''}
      </div>
    </div>`;
  }).join('');
}
function editUser(idx){
  const u=(CFG.users||[]).find(x=>x.idx===idx);if(!u)return;
  $('u_form_title').textContent='编辑成员: '+u.name;
  $('u_idx').value=idx;$('u_name').value=u.name;$('u_sex').value=u.male?'1':'0';
  $('u_age').value=u.age;$('u_ht').value=Math.round(u.heightM*100);
  $('u_wt').value=u.lastWeight>0?u.lastWeight.toFixed(1):'';
}
function resetUserForm(){
  $('u_form_title').textContent='添加成员';
  $('u_idx').value='-1';$('u_name').value='';$('u_sex').value='1';
  $('u_age').value='28';$('u_ht').value='175';$('u_wt').value='';
}
async function postForm(url,obj){
  const p=new URLSearchParams();
  for(const k in obj)p.append(k,obj[k]);
  const r=await fetch(url,{method:'POST',body:p});
  return await r.text();
}
async function saveUser(){
  const name=$('u_name').value.trim();
  if(!name){toast('请输入姓名');return;}
  const res=await postForm('/api/user',{
    op:'save',idx:$('u_idx').value,name,sex:$('u_sex').value,
    age:$('u_age').value,ht:(parseFloat($('u_ht').value)/100).toFixed(2),
    wt:$('u_wt').value||'0'
  });
  if(res==='OK'){toast('成员已保存');resetUserForm();await loadConfig();await pollState();}
  else toast('保存失败: '+res);
}
async function delUser(idx){
  if(!confirm('确定删除该成员吗？'))return;
  const res=await postForm('/api/user',{op:'del',idx});
  if(res==='OK'){toast('已删除');await loadConfig();await pollState();}
}
async function selectUser(idx){
  const res=await postForm('/api/user',{op:'select',idx});
  if(res==='OK'){CFG.active=parseInt(idx);renderUsers();toast('已切换当前用户并重算');await pollState();}
}
async function toggleAuto(on){
  await postForm('/api/user',{op:'auto',val:on?'1':'0'});
  toast(on?'已开启自动识别':'已关闭自动识别');
}
async function saveTol(){
  const v=parseFloat($('u_tol').value);
  if(!v||v<1){toast('请输入有效容差');return;}
  await postForm('/api/user',{op:'tol',val:v.toFixed(1)});
  toast('容差已保存');
}
async function doImpedance(){
  toast('正在扫描 8 电极阻抗...');
  await fetch('/impedance',{method:'POST'});
  await pollState();toast('测量完成');
}
async function toggleHeater(on){
  await fetch('/heater?on='+(on?'1':'0'),{method:'POST'});
  toast(on?'加热已开启':'加热已关闭');
}
async function loadConfig(){
  try{
    const d=await (await fetch('/api/config')).json();
    CFG=d;
    $('c_ssid').value=d.ssid||'';$('c_pass').value=d.pass||'';
    $('c_mh').value=d.mh||'';$('c_mp').value=d.mp||1883;$('c_mu').value=d.mu||'';$('c_mw').value=d.mw||'';
    $('c_hp').value=d.hp;$('c_hmax').value=d.hmax||60;$('c_op').value=d.op||'';
    $('c_baud').value=String(d.baud||115200);$('c_whi').value=d.whi;$('c_wlo').value=d.wlo;
    $('c_wdiv').value=d.wdiv;$('c_woff').value=d.woff;$('c_zs').value=d.zs;$('c_zo').value=d.zo;
    $('sw_auto').checked=!!d.auto;$('u_tol').value=d.tol||5;
    renderUsers();
  }catch(e){}
}
async function saveNet(){await postForm('/api/save',{ssid:$('c_ssid').value,pass:$('c_pass').value,reconn:'1'});toast('Wi-Fi 已保存，正在重连');}
async function saveMqtt(){await postForm('/api/save',{mh:$('c_mh').value,mp:$('c_mp').value,mu:$('c_mu').value,mw:$('c_mw').value});toast('MQTT 已保存');}
async function saveMisc(){await postForm('/api/save',{hp:$('c_hp').value,hmax:$('c_hmax').value,op:$('c_op').value});toast('硬件设置已保存');}
async function saveCal(){await postForm('/api/save',{baud:$('c_baud').value,whi:$('c_whi').value,wlo:$('c_wlo').value,wdiv:$('c_wdiv').value,woff:$('c_woff').value,zs:$('c_zs').value,zo:$('c_zo').value});toast('校准参数已保存');}
async function pollState(){
  if(OTA_BUSY)return;
  try{
    const d=await (await fetch('/api/state')).json();
    $('ver_badge').textContent='v'+(d.version||'1.1.0');
    $('m_weight').textContent=(d.weight_kg||0).toFixed(2);
    $('m_fat').textContent=d.body_valid?d.body_fat_percent.toFixed(1):'-';
    $('m_bmi').textContent=d.bmi>0?d.bmi.toFixed(1):'-';
    $('m_mus').textContent=d.body_valid?d.skeletal_muscle_percent.toFixed(1):'-';
    $('m_wat').textContent=d.body_valid?d.water_percent.toFixed(1):'-';
    $('m_ffm').textContent=d.body_valid?d.fat_free_mass_kg.toFixed(1):'-';
    $('m_bmr').textContent=d.body_valid?Math.round(d.bmr_kcal):'-';
    $('m_bone').textContent=d.body_valid?d.bone_mass_kg.toFixed(2):'-';
    $('m_imp').textContent=d.impedance_ohm>0?d.impedance_ohm.toFixed(0):'-';
    const [bl,bc]=bmiLabel(d.bmi);
    $('m_bmi_tag').textContent=bl;$('m_bmi_tag').className='badge '+bc;
    $('m_user_badge').textContent=(d.user_matched?'已识别: ':'当前: ')+(d.user_name||'-');
    $('stab_note').style.display=d.measuring?'block':'none';
    $('b_wifi').classList.toggle('ok',!!d.wifi_ok);
    $('b_mqtt').classList.toggle('ok',!!d.mqtt_ok);
    $('mq_st').textContent=d.mqtt_ok?'已连接':'未连接';$('mq_st').classList.toggle('ok',!!d.mqtt_ok);
    $('b_mcu').classList.toggle('ok',!!d.mcu_alive);
    $('b_cs').classList.toggle('ok',!!d.cs_ok);
    $('sw_heat').checked=!!d.heater;
    if(d.user_index!==undefined&&d.user_index!==CFG.active){CFG.active=d.user_index;renderUsers();}
    $('i_ver').textContent='v'+(d.version||'1.1.0');
    $('i_ip').textContent=d.ip||'-';
    $('i_rssi').textContent=(d.rssi||0)+' dBm';
    $('i_heap').textContent=d.free_heap?Math.round(d.free_heap/1024)+' KB':'-';
    $('i_hw').textContent=(d.mcu_alive?'MCU在线':'MCU休眠')+' / '+(d.cs_ok?'CS正常':'CS待测');
    if(Array.isArray(d.history)){
      $('hist_cnt').textContent=d.history.length+' 条';
      $('hist_list').innerHTML=d.history.length?d.history.map(h=>
        `<div class="h-row"><div><b>${esc(h.u)}</b> · ${h.w.toFixed(2)} kg</div><div style="color:var(--muted)">体脂 ${h.f.toFixed(1)}% · BMI ${h.b.toFixed(1)}</div></div>`
      ).join(''):'<div class="empty">上秤稳定后会自动记录在这里</div>';
    }
  }catch(e){}
}
async function loadDebug(){try{$('dbg_log').textContent=await (await fetch('/api/debug')).text();}catch(e){}}
function uploadOta(){
  const f=$('ota_file').files[0];if(!f){toast('请先选择 .bin 固件');return;}
  if(!confirm(`确认上传 ${f.name} 进行升级？`))return;
  const btn=$('ota_btn');btn.disabled=true;btn.textContent='上传升级中...';
  OTA_BUSY=true;
  const fd=new FormData();fd.append('firmware',f,f.name);
  const xhr=new XMLHttpRequest();xhr.open('POST','/update',true);
  xhr.upload.onprogress=e=>{if(e.lengthComputable){const p=Math.min(99,e.loaded*100/e.total);$('ota_bar').style.width=p.toFixed(1)+'%';$('ota_pct').textContent=p.toFixed(1)+'%';}};
  xhr.onload=()=>{
    if(xhr.status===200&&xhr.responseText.indexOf('Success')!==-1){
      $('ota_bar').style.width='100%';$('ota_pct').textContent='100%';
      toast('升级成功，设备正在重启...');
    }else{
      OTA_BUSY=false;
      toast('升级失败: '+(xhr.responseText.replace(/<[^>]+>/g,'').trim()||xhr.status));
      btn.disabled=false;btn.textContent='上传固件升级';
    }
  };
  xhr.onerror=()=>{OTA_BUSY=false;toast('上传中断');btn.disabled=false;btn.textContent='上传固件升级';};
  xhr.send(fd);
}
async function rebootDev(){if(!confirm('确定重启设备吗？'))return;await fetch('/api/reboot',{method:'POST'});toast('正在重启...');}
$('theme_btn').onclick=()=>{const n=document.documentElement.getAttribute('data-theme')==='dark'?'light':'dark';document.documentElement.setAttribute('data-theme',n);localStorage.setItem('s7_theme',n);};
const st=localStorage.getItem('s7_theme');if(st)document.documentElement.setAttribute('data-theme',st);
loadConfig().then(pollState);
setInterval(pollState,2000);
</script>
</body>
</html>
)rawliteral";
