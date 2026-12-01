#pragma once
// =============================================================================
// web_ui.h — Giao diện Web Controller nhúng PROGMEM (100% Offline, PWA iPhone)
//
// Tối ưu độ trễ:
//   - Gửi lệnh bay bằng WebSocket Binary ArrayBuffer cố định 12 bytes @ 50Hz
//     (khớp 1:1 với WsBinaryCtrlPacket trong web_server_manager.h)
//   - Kiểm soát nghẽn ws.bufferedAmount <= 128 tránh bufferbloat trên TCP
//   - Hỗ trợ "Thêm vào Màn hình chính" (PWA toàn màn hình ngang trên iOS Safari)
//   - Dual Joystick đa chạm (Mode 2) + Telemetry + PID Tuning lưu Flash NVS
// =============================================================================

#include <Arduino.h>

static const char WEB_UI_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no,viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="apple-mobile-web-app-title" content="DroneTapBay">
<title>DroneTapBay</title>
<style>
*{box-sizing:border-box;-webkit-user-select:none;user-select:none;-webkit-touch-callout:none;touch-action:none}
html,body{margin:0;padding:0;width:100%;height:100%;overflow:hidden;background:#080d18;color:#e2e8f0;font-family:-apple-system,BlinkMacSystemFont,system-ui,sans-serif}
.app{display:flex;flex-direction:column;height:100%;padding:max(6px,env(safe-area-inset-top)) max(10px,env(safe-area-inset-right)) max(6px,env(safe-area-inset-bottom)) max(10px,env(safe-area-inset-left));gap:6px}
.top{display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:nowrap}
.pill{display:inline-flex;align-items:center;gap:6px;padding:5px 10px;border-radius:8px;background:rgba(255,255,255,.07);font:700 12px ui-monospace,monospace}
.dot{width:9px;height:9px;border-radius:50%;background:#ef4444}
.dot.ok{background:#22c55e;box-shadow:0 0 8px #22c55e}
.rtt{padding:2px 6px;border-radius:4px;font-size:11px;background:rgba(34,197,94,.2);color:#4ade80}
.st{padding:5px 10px;border-radius:8px;font:800 12px ui-monospace,monospace;border:1px solid rgba(250,204,21,.5);background:rgba(250,204,21,.15);color:#fde047}
.st.armed{border-color:#22c55e;background:rgba(34,197,94,.2);color:#4ade80}
.st.fs{border-color:#ef4444;background:rgba(239,68,68,.25);color:#f87171}
.btns{display:flex;gap:6px;align-items:center}
button{border:none;border-radius:8px;padding:7px 12px;font:800 12px ui-monospace,monospace;cursor:pointer;color:#fff;background:rgba(255,255,255,.12)}
button:active{transform:scale(.96)}
.b-mode{background:rgba(59,130,246,.35)}
.b-mode.acro{background:rgba(168,85,247,.45)}
.b-arm{background:#22c55e;color:#052e16;min-width:74px}
.b-arm.on{background:#f59e0b;color:#000}
.b-stop{background:#dc2626;color:#fff;min-width:64px}
.banner{display:flex;justify-content:space-between;align-items:center;padding:4px 10px;border-radius:6px;background:rgba(255,255,255,.05);font:600 11px ui-monospace,monospace;color:#cbd5e1}
.main{flex:1;display:flex;align-items:center;justify-content:space-between;gap:10px;min-height:0}
.stick-wrap{display:flex;flex-direction:column;align-items:center;gap:5px}
.pad{position:relative;width:min(38vw,54vh,190px);height:min(38vw,54vh,190px);border-radius:50%;background:radial-gradient(circle,rgba(255,255,255,.08),rgba(0,0,0,.55));border:2px solid rgba(255,255,255,.22)}
.pad::before,.pad::after{content:"";position:absolute;background:rgba(255,255,255,.12)}
.pad::before{left:50%;top:12px;bottom:12px;width:1px}
.pad::after{top:50%;left:12px;right:12px;height:1px}
.knob{position:absolute;width:60px;height:60px;margin:-30px 0 0 -30px;left:50%;top:50%;border-radius:50%;border:2px solid rgba(255,255,255,.85);background:radial-gradient(circle at 35% 35%,#38bdf8,#0284c7);box-shadow:0 0 12px rgba(56,189,248,.45)}
.knob.r{background:radial-gradient(circle at 35% 35%,#fb923c,#c2410c);box-shadow:0 0 12px rgba(251,146,60,.45)}
.s-lbl{font:700 11px system-ui;color:#f8fafc}
.s-val{font:600 11px ui-monospace,monospace;color:#94a3b8}
.center{display:flex;flex-direction:column;align-items:center;gap:8px;flex:1;max-width:270px}
.hud{width:100%;padding:10px;border-radius:12px;background:rgba(0,0,0,.45);border:1px solid rgba(255,255,255,.14)}
.angles{display:flex;justify-content:space-around;text-align:center;margin-bottom:8px}
.angles small{display:block;font:700 9px ui-monospace,monospace;color:#94a3b8}
.angles b{font:800 14px ui-monospace,monospace}
.motors{display:grid;grid-template-columns:1fr 1fr;gap:6px 10px}
.m-row{font:700 10px ui-monospace,monospace}
.m-head{display:flex;justify-content:space-between;color:#94a3b8;margin-bottom:2px}
.m-head span:last-child{color:#f8fafc}
.bar{height:6px;border-radius:99px;background:rgba(255,255,255,.12);overflow:hidden}
.bar i{display:block;height:100%;width:0%;background:#22c55e;border-radius:99px;transition:width 60ms linear}
.b-zero{background:rgba(56,189,248,.16);color:#38bdf8;font-size:11px;padding:6px 14px}
.modal{position:fixed;inset:0;background:rgba(2,6,23,.82);display:none;align-items:center;justify-content:center;z-index:50;padding:12px}
.modal.open{display:flex}
.card{width:min(520px,96vw);max-height:90vh;overflow-y:auto;background:#0f172a;border:1px solid #334155;border-radius:12px;padding:14px;touch-action:pan-y}
.card h3{margin:0 0 10px;font-size:15px;display:flex;justify-content:space-between;align-items:center}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.field{background:#1e293b;padding:7px 9px;border-radius:8px}
.field label{display:flex;justify-content:space-between;font:700 11px ui-monospace,monospace;color:#cbd5e1;margin-bottom:4px}
.field input[type=number]{width:100%;background:#0f172a;color:#38bdf8;border:1px solid #334155;border-radius:6px;padding:5px 7px;font:700 13px ui-monospace,monospace;touch-action:auto;-webkit-user-select:text;user-select:text}
.m-act{display:flex;justify-content:space-between;gap:8px;margin-top:12px}
.sync{display:flex;align-items:center;gap:8px;font-size:12px;margin-bottom:10px;color:#93c5fd}
</style>
</head>
<body>
<div class="app">
  <div class="top">
    <div style="display:flex;gap:6px;align-items:center">
      <div class="pill"><span id="dot" class="dot"></span><span id="lnk">WS BIN 12B</span><span id="rtt" class="rtt">--ms</span></div>
      <div id="st" class="st">DISARMED</div>
    </div>
    <div class="btns">
      <button id="bMode" class="b-mode">STAB</button>
      <button id="bPid">PID</button>
      <button id="bArm" class="b-arm">ARM</button>
      <button id="bStop" class="b-stop">STOP</button>
    </div>
  </div>
  <div class="banner">
    <span id="msg">Đang kết nối WebSocket Binary (192.168.4.1/ws)...</span>
    <span id="proto">BIN 12B · 50Hz</span>
  </div>
  <div class="main">
    <div class="stick-wrap">
      <div id="padL" class="pad"><div id="knobL" class="knob"></div></div>
      <div class="s-lbl">GA / XOAY (MODE 2)</div>
      <div id="valL" class="s-val">THR 1000µs · YAW +0°/s</div>
    </div>
    <div class="center">
      <div class="hud">
        <div class="angles">
          <div><small>ROLL</small><b id="aR" style="color:#38bdf8">+0.0°</b></div>
          <div><small>PITCH</small><b id="aP" style="color:#fb923c">+0.0°</b></div>
          <div><small>YAW</small><b id="aY" style="color:#c084fc">+0.0°</b></div>
        </div>
        <div class="motors">
          <div class="m-row"><div class="m-head"><span>M1 FL</span><span id="m1v">1000</span></div><div class="bar"><i id="m1b"></i></div></div>
          <div class="m-row"><div class="m-head"><span>M2 FR</span><span id="m2v">1000</span></div><div class="bar"><i id="m2b"></i></div></div>
          <div class="m-row"><div class="m-head"><span>M3 RL</span><span id="m3v">1000</span></div><div class="bar"><i id="m3b"></i></div></div>
          <div class="m-row"><div class="m-head"><span>M4 RR</span><span id="m4v">1000</span></div><div class="bar"><i id="m4b"></i></div></div>
        </div>
      </div>
      <button id="bZero" class="b-zero">HẠ GA VỀ 0%</button>
    </div>
    <div class="stick-wrap">
      <div id="padR" class="pad"><div id="knobR" class="knob r"></div></div>
      <div class="s-lbl">NGHIÊNG / TIẾN LÙI</div>
      <div id="valR" class="s-val">R +0.0° · P +0.0°</div>
    </div>
  </div>
</div>

<!-- PID Tuning Modal -->
<div id="pidModal" class="modal">
  <div class="card">
    <h3><span>Hiệu chỉnh PID (Flash NVS)</span><button id="bClosePid">Đóng</button></h3>
    <label class="sync"><input type="checkbox" id="syncRP" checked> Đồng bộ Roll ↔ Pitch (Khung chữ X đối xứng)</label>
    <div class="grid">
      <div class="field"><label>Angle Kp (Roll)</label><input id="akp_r" type="number" step="0.1" value="2.5"></div>
      <div class="field"><label>Angle Kp (Pitch)</label><input id="akp_p" type="number" step="0.1" value="2.5"></div>
      <div class="field"><label>Rate Kp (Roll)</label><input id="rkp_r" type="number" step="0.05" value="0.45"></div>
      <div class="field"><label>Rate Kp (Pitch)</label><input id="rkp_p" type="number" step="0.05" value="0.45"></div>
      <div class="field"><label>Rate Ki (Roll)</label><input id="rki_r" type="number" step="0.02" value="0.0"></div>
      <div class="field"><label>Rate Ki (Pitch)</label><input id="rki_p" type="number" step="0.02" value="0.0"></div>
      <div class="field"><label>Rate Kd (Roll)</label><input id="rkd_r" type="number" step="0.002" value="0.012"></div>
      <div class="field"><label>Rate Kd (Pitch)</label><input id="rkd_p" type="number" step="0.002" value="0.012"></div>
      <div class="field"><label>Yaw Kp</label><input id="rkp_y" type="number" step="0.1" value="1.2"></div>
      <div class="field"><label>Yaw Ki</label><input id="rki_y" type="number" step="0.02" value="0.10"></div>
    </div>
    <div class="m-act">
      <button id="bResetPid" style="background:#b91c1c">Khôi phục mặc định</button>
      <button id="bSavePid" style="background:#16a34a">Lưu vào Flash</button>
    </div>
  </div>
</div>

<script>
const $=id=>document.getElementById(id);
const MAX_ANG=25, MAX_YAW=150;
let ws=null, seq=0, armed=0, estop=0, acro=0;
let thr=1000, yaw=0, roll=0, pitch=0;

// Pre-allocated 12-byte Binary Frame (Zero-GC)
const ctrlBuf=new ArrayBuffer(12);
const ctrlView=new DataView(ctrlBuf);
const ctrlBytes=new Uint8Array(ctrlBuf);

function sendCtrlBinary(force=false){
  if(!ws||ws.readyState!==1) return;
  if(!force && ws.bufferedAmount>128) return; // Tránh bufferbloat TCP
  seq=(seq+1)&0xFF;
  ctrlView.setUint8(0, 0xA5);
  ctrlView.setUint8(1, seq);
  ctrlView.setUint16(2, Math.round(thr), true);
  ctrlView.setInt16(4, Math.round(roll*10), true);
  ctrlView.setInt16(6, Math.round(pitch*10), true);
  ctrlView.setInt16(8, Math.round(yaw*10), true);
  ctrlView.setUint8(10, (armed?1:0)|(estop?2:0)|(acro?4:0));
  let x=0; for(let i=0;i<11;i++) x^=ctrlBytes[i];
  ctrlView.setUint8(11, x);
  ws.send(ctrlBuf);
}

function connectWs(){
  const proto=location.protocol==='https:'?'wss':'ws';
  ws=new WebSocket(proto+'://'+location.host+'/ws');
  ws.binaryType='arraybuffer';
  ws.onopen=()=>{
    $('dot').classList.add('ok');
    $('lnk').textContent='WS BIN 12B';
    $('msg').textContent='Đã kết nối ESP32 (TCP_NODELAY + Binary 12B)';
  };
  ws.onclose=()=>{
    $('dot').classList.remove('ok');
    $('lnk').textContent='MẤT SÓNG';
    $('rtt').textContent='--ms';
    setTimeout(connectWs, 800);
  };
  ws.onmessage=e=>{
    if(typeof e.data!=='string') return;
    try{
      const d=JSON.parse(e.data);
      if(d.type==='pong'){
        const ms=Math.max(0, Date.now()-d.ts);
        $('rtt').textContent=ms+'ms';
      }else if(d.type==='telem'){
        $('aR').textContent=(d.roll>=0?'+':'')+d.roll.toFixed(1)+'°';
        $('aP').textContent=(d.pitch>=0?'+':'')+d.pitch.toFixed(1)+'°';
        $('aY').textContent=(d.yaw>=0?'+':'')+d.yaw.toFixed(1)+'°';
        const st=$('st'); st.textContent=d.st;
        st.className='st'+(d.st==='ARMED'?' armed':(d.st==='FAILSAFE'?' fs':''));
        if(d.msg) $('msg').textContent=d.msg;
        [d.m1,d.m2,d.m3,d.m4].forEach((v,i)=>{
          $('m'+(i+1)+'v').textContent=v;
          const pct=Math.max(0,Math.min(100,(v-1000)/10));
          const b=$('m'+(i+1)+'b'); b.style.width=pct+'%';
          b.style.background=pct>75?'#ef4444':(pct>40?'#f59e0b':'#22c55e');
        });
      }else if(d.type==='pid'){
        ['akp_r','akp_p','rkp_r','rki_r','rkd_r','rkp_p','rki_p','rkd_p','rkp_y','rki_y'].forEach(k=>{
          if(d[k]!==undefined) $(k).value=d[k];
        });
      }
    }catch(_){}
  };
}
connectWs();

// 50Hz Binary Control Loop (20ms) + 1Hz RTT Ping
setInterval(()=>sendCtrlBinary(false), 20);
setInterval(()=>{
  if(ws&&ws.readyState===1) ws.send(JSON.stringify({cmd:'ping',ts:Date.now()}));
}, 1000);

// Multi-touch Joystick Driver
function bindStick(padEl, knobEl, holdY, onVal){
  let tid=null, yHold=0;
  function render(nx, ny){
    const r=padEl.clientWidth/2 - 30;
    const ox=nx*r;
    const oy=holdY ? (1-2*ny)*r : (-ny*r);
    knobEl.style.transform=`translate(${ox}px,${oy}px)`;
  }
  function update(clientX, clientY){
    const rc=padEl.getBoundingClientRect();
    const cx=rc.left+rc.width/2, cy=rc.top+rc.height/2;
    const r=rc.width/2 - 30;
    let dx=clientX-cx, dy=clientY-cy;
    if(holdY){
      dx=Math.max(-r,Math.min(r,dx)); dy=Math.max(-r,Math.min(r,dy));
      let nx=dx/r, ny=(r-dy)/(2*r);
      if(ny<0.04) ny=0; if(Math.abs(nx)<0.08) nx=0;
      yHold=ny; render(nx,ny); onVal(nx,ny);
    }else{
      const dist=Math.hypot(dx,dy);
      if(dist>r){ dx=dx/dist*r; dy=dy/dist*r; }
      let nx=dx/r, ny=-dy/r;
      if(Math.abs(nx)<0.05) nx=0; if(Math.abs(ny)<0.05) ny=0;
      render(nx,ny); onVal(nx,ny);
    }
  }
  padEl.addEventListener('touchstart',e=>{
    if(tid!==null) return;
    const t=e.changedTouches[0]; tid=t.identifier; update(t.clientX,t.clientY);
  },{passive:false});
  padEl.addEventListener('touchmove',e=>{
    for(const t of e.changedTouches) if(t.identifier===tid) update(t.clientX,t.clientY);
  },{passive:false});
  const end=e=>{
    for(const t of e.changedTouches) if(t.identifier===tid){
      tid=null;
      if(holdY){ render(0,yHold); onVal(0,yHold); }
      else { render(0,0); onVal(0,0); }
    }
  };
  padEl.addEventListener('touchend',end); padEl.addEventListener('touchcancel',end);
  // Mouse support for desktop testing
  let md=false;
  padEl.addEventListener('mousedown',e=>{md=true;update(e.clientX,e.clientY);});
  window.addEventListener('mousemove',e=>{if(md)update(e.clientX,e.clientY);});
  window.addEventListener('mouseup',()=>{if(md){md=false;if(holdY){render(0,yHold);onVal(0,yHold);}else{render(0,0);onVal(0,0);}}});
  if(holdY) render(0,0);
  return { resetY(){ yHold=0; render(0,0); onVal(0,0); } };
}

const leftStick=bindStick($('padL'),$('knobL'),true,(nx,ny)=>{
  thr=1000+ny*1000; yaw=-nx*MAX_YAW;
  $('valL').textContent=`THR ${Math.round(thr)}µs · YAW ${yaw>=0?'+':''}${Math.round(yaw)}°/s`;
});
bindStick($('padR'),$('knobR'),false,(nx,ny)=>{
  roll=nx*MAX_ANG; pitch=-ny*MAX_ANG;
  $('valR').textContent=`R ${roll>=0?'+':''}${roll.toFixed(1)}° · P ${pitch>=0?'+':''}${pitch.toFixed(1)}°`;
});

$('bZero').onclick=()=>{ leftStick.resetY(); sendCtrlBinary(true); };
$('bArm').onclick=()=>{
  armed=armed?0:1; if(armed) estop=0;
  $('bArm').textContent=armed?'DISARM':'ARM';
  $('bArm').classList.toggle('on',!!armed);
  sendCtrlBinary(true);
};
$('bStop').onclick=()=>{
  estop=1; armed=0; leftStick.resetY();
  $('bArm').textContent='ARM'; $('bArm').classList.remove('on');
  sendCtrlBinary(true); sendCtrlBinary(true);
};
$('bMode').onclick=()=>{
  acro=acro?0:1;
  $('bMode').textContent=acro?'ACRO':'STAB';
  $('bMode').classList.toggle('acro',!!acro);
  sendCtrlBinary(true);
};

// PID Modal
$('bPid').onclick=()=>{
  $('pidModal').classList.add('open');
  if(ws&&ws.readyState===1) ws.send(JSON.stringify({cmd:'get_pid'}));
};
$('bClosePid').onclick=()=>$('pidModal').classList.remove('open');
$('bSavePid').onclick=()=>{
  const s=$('syncRP').checked;
  const p={
    cmd:'set_pid',
    akp_r:+$('akp_r').value, akp_p:+(s?$('akp_r').value:$('akp_p').value),
    rkp_r:+$('rkp_r').value, rki_r:+$('rki_r').value, rkd_r:+$('rkd_r').value,
    rkp_p:+(s?$('rkp_r').value:$('rkp_p').value), rki_p:+(s?$('rki_r').value:$('rki_p').value), rkd_p:+(s?$('rkd_r').value:$('rkd_p').value),
    rkp_y:+$('rkp_y').value, rki_y:+$('rki_y').value
  };
  if(ws&&ws.readyState===1) ws.send(JSON.stringify(p));
  $('pidModal').classList.remove('open');
};
$('bResetPid').onclick=()=>{
  if(ws&&ws.readyState===1) ws.send(JSON.stringify({cmd:'reset_pid'}));
};
</script>
</body>
</html>
)rawliteral";
