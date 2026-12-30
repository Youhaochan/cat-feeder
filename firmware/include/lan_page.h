#pragma once

static const char kLanPage[] = R"HTML(<!doctype html>
<html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="referrer" content="no-referrer">
<title>小猫喂食器</title><style>
:root{font-family:system-ui,sans-serif;color:#20382d;background:#f1f5f1}body{max-width:680px;margin:auto;padding:20px}h1{font-size:26px}h2{font-size:19px}section{background:white;border:1px solid #dce5dc;border-radius:16px;padding:20px;margin:16px 0}button{font:inherit;font-weight:600;border:0;border-radius:10px;padding:14px 18px;margin:4px;background:#25734a;color:white;cursor:pointer}button:disabled{opacity:.45;cursor:default}.stop{background:#b43333;width:100%;margin:16px 0 0;font-size:20px}.muted{color:#637367;font-size:14px;line-height:1.6}#message{min-height:24px}#photo{display:block;width:100%;min-height:100px;object-fit:contain;background:#eef2ee;border-radius:10px;margin:12px 0}label{display:inline-block;padding:10px 0}input{width:20px;height:20px;vertical-align:middle}#state{font-weight:700}footer{font-size:13px;color:#637367;line-height:1.6}
#dutySlider{display:block;width:100%;height:32px;accent-color:#25734a;margin:8px 0}#dutyInput{width:90px;height:auto;font:inherit;padding:10px;border:1px solid #aabbad;border-radius:8px}.duty-row{display:flex;align-items:center;gap:12px;flex-wrap:wrap}#dutyCurrent{font-weight:600}
.schedule-row{display:flex;align-items:center;gap:12px;flex-wrap:wrap}.schedule-row input[type=time]{width:auto;height:auto;font:inherit;padding:10px;border:1px solid #aabbad;border-radius:8px}.secondary{background:#eaf0eb;color:#20382d}#feedHistory{padding-left:22px}#feedHistory li{margin:8px 0;line-height:1.5;font-variant-numeric:tabular-nums}
#turnsInput{width:80px;height:auto;font:inherit;padding:10px;border:1px solid #aabbad;border-radius:8px}
</style><h1>小猫喂食器</h1><p class="muted">手机与设备连接同一个家庭网络</p>
<section><h2>立即投喂</h2><p id="state" role="status">正在读取设备状态…</p><p id="detail" class="muted"></p>
<div class="schedule-row"><label for="turnsInput">每次投喂圈数</label><input id="turnsInput" type="number" min="1" step="1" inputmode="numeric" disabled><button id="saveTurns" class="secondary" disabled>保存圈数</button></div>
<p id="turnsMessage" role="status" class="muted"></p><button id="feed" disabled>立即投喂</button>
<button id="stop" class="stop">立即停止</button><p id="message" role="status"></p></section>
<section><h2>每日定时投喂</h2><p id="scheduleCurrent" role="status">正在读取定时设置…</p>
<p class="muted" id="scheduleLabel">投喂时间（北京时间）</p><div id="scheduleTimes" role="group" aria-labelledby="scheduleLabel"></div>
<div class="schedule-row"><button id="addSchedule" class="secondary" disabled>添加时间</button><label><input id="scheduleEnabled" type="checkbox" disabled> 启用定时</label><button id="saveSchedule" disabled>保存定时</button></div>
<p id="scheduleValidation" class="muted"></p>
<p id="scheduleClock" class="muted"></p><p id="scheduleMessage" role="status"></p></section>
<section><h2>投喂记录</h2><p id="feedCount">正在读取投喂记录…</p><p id="stallCount"></p><ul id="feedHistory"></ul><p id="historyState" class="muted"></p></section>
<section><h2>电机占空比</h2><p id="dutyCurrent" role="status">正在读取设备设置…</p><label for="dutySlider">调整数值（32～255）</label><input id="dutySlider" type="range" min="32" max="255" step="1" value="180" disabled><div class="duty-row"><input id="dutyInput" type="number" min="32" max="255" step="1" value="180" inputmode="numeric" aria-label="占空比数值" disabled><span id="dutyTarget">待设置值：180 / 255（70.6%）</span></div><button id="applyDuty" disabled>应用占空比</button><p class="muted">点击应用后生效。停止时设置不会启动电机，运行中应用可即时调速。本次设置在设备重启后恢复为固件默认值。</p></section>
<section><h2>相机图片</h2><p id="cameraState" class="muted">正在检查相机…</p><img id="photo" alt="尚未取得相机图片" referrerpolicy="no-referrer"><button id="capture" disabled>拍一张 / 刷新图片</button><label><input id="auto" type="checkbox"> 每 2 秒更新图片</label><p id="photoTime" class="muted">这是照片刷新，当前未提供连续视频流。</p></section>
<footer>网页发起的投喂在设备断网时会停止。设备校时后可离线执行定时投喂。当前网页仅供可信家庭局域网使用。</footer>
<script>
let statusBusy=false, online=false, running=false, buttonHeld=false, commandBusy=false, cameraReady=false, pictureBusy=false, imageToken='', imagePort=81, lastStatus=0;
let motorReady=false, encoderReady=false;
let deviceDuty=null, dutyDirty=false, pendingDuty=null, dutyPendingAt=0;
let savedSchedule=null, scheduleDirty=false, pendingSchedule=null, storageReady=false, scheduleLimit=0;
let savedTurns=null, turnsDirty=false, pendingTurns=null, turnLimit=0;
const scheduleRows=[];
const $=id=>document.getElementById(id), msg=t=>$('message').textContent=t;
const scheduleMsg=text=>$('scheduleMessage').textContent=text;
const feedingTime=new Intl.DateTimeFormat('zh-CN',{timeZone:'Asia/Shanghai',year:'numeric',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit',second:'2-digit',hourCycle:'h23'});
const sourceNames={button:'实体按钮',serial:'串口',web:'网页',scheduled:'定时'};
const driveFaults={stall_failed:'堵转或无有效编码器信号，已停机',feed_timeout:'超过运行保护时间，已停机',encoder_fault:'编码器读取异常，已停机',motor_unavailable:'电机不可用，已停机'};
const historyFaults={stalled:driveFaults.stall_failed,timeout:driveFaults.feed_timeout,encoder_fault:driveFaults.encoder_fault,motor_fault:driveFaults.motor_unavailable};
const formatMinute=minute=>[Math.floor(minute/60),minute%60].map(n=>String(n).padStart(2,'0')).join(':');
function draftSchedule(){
  const minutes=[];
  for(const {time} of scheduleRows){
    const match=/^([01]\d|2[0-3]):([0-5]\d)$/.exec(time.value);
    if(!match)return {error:'请选择每一项的投喂时间。'};
    const minute=Number(match[1])*60+Number(match[2]);
    if(minutes.includes(minute))return {error:'每个投喂时间只能设置一次。'};
    minutes.push(minute);
  }
  return {minutes:minutes.sort((a,b)=>a-b),enabled:$('scheduleEnabled').checked};
}
function scheduleChanged(){
  scheduleDirty=true;
  scheduleMsg('');
  updateButtons();
}
function addScheduleRow(value){
  const element=document.createElement('div');
  const time=document.createElement('input');
  const remove=document.createElement('button');
  element.className='schedule-row';
  time.type='time';
  time.required=true;
  time.value=value;
  time.setAttribute('aria-label','投喂时间（北京时间）');
  time.oninput=scheduleChanged;
  remove.type='button';
  remove.className='secondary';
  remove.textContent='删除';
  const row={time,remove};
  remove.onclick=()=>{
    if(remove.disabled)return;
    scheduleRows.splice(scheduleRows.indexOf(row),1);
    element.remove();
    if(!scheduleRows.length)$('scheduleEnabled').checked=false;
    scheduleChanged();
  };
  element.append(time,remove);
  $('scheduleTimes').append(element);
  scheduleRows.push(row);
  return time;
}
const sameSchedule=(a,b)=>a&&b&&a.enabled===b.enabled&&a.minutes.length===b.minutes.length&&a.minutes.every((minute,i)=>minute===b.minutes[i]);
function syncSchedule(s){
  storageReady=s.storage_ready;
  scheduleLimit=s.schedule_limit;
  const current={minutes:s.schedule_minutes,enabled:s.schedule_enabled};
  let refreshDraft=!sameSchedule(savedSchedule,current);
  savedSchedule=current;
  $('scheduleCurrent').textContent=current.enabled?`已启用 · 每天 ${current.minutes.map(formatMinute).join('、')} · 每次 ${s.feed_turns} 圈`:'定时投喂已关闭';
  $('scheduleClock').textContent=!storageReady?'设备存储不可用。':s.clock_ready?'设备时间已同步。':'设备正在等待网络校时。';
  if(pendingSchedule){
    if(sameSchedule(savedSchedule,pendingSchedule)){
      pendingSchedule=null;scheduleDirty=false;refreshDraft=true;scheduleMsg('已保存定时设置。');
    }else if(Date.now()-pendingSchedule.sentAt>5000){
      pendingSchedule=null;scheduleMsg('尚未确认保存，请核对启用状态和时间。');
    }
  }
  if(!scheduleDirty&&refreshDraft){
    scheduleRows.length=0;
    $('scheduleTimes').replaceChildren();
    savedSchedule.minutes.forEach(minute=>addScheduleRow(formatMinute(minute)));
    $('scheduleEnabled').checked=savedSchedule.enabled;
  }
}
function renderHistory(s){
  $('feedCount').textContent=`累计投喂 ${s.feed_count} 次`;
  $('stallCount').textContent=`累计堵转 ${s.stall_count} 次`;
  $('historyState').textContent=!s.history_saved?'最新记录未能保存到设备存储。':s.feed_count?'显示最近 20 次运行，包含提前停止的记录。':'暂无投喂记录。';
  const items=s.history.map(record=>{
    const item=document.createElement('li');
    const time=record.time?feedingTime.format(record.time*1000):'时间未同步';
    const outcome=historyFaults[record.outcome]||(record.completed?'已完成':`提前停止（${(record.duration_ms/1000).toFixed(1)} 秒）`);
    const counts=Number.isInteger(record.counts)?` · 已转 ${(record.counts/s.counts_per_turn).toFixed(2)} 圈`:'';
    const stalls=Number.isInteger(record.stalls)?` · 堵转 ${record.stalls} 次`:' · 无堵转次数记录';
    const reversals=record.reversals?` · 换向 ${record.reversals} 次`:'';
    item.textContent=`${time} · ${sourceNames[record.source]||'来源未知'} · ${outcome}${counts}${stalls}${reversals}`;
    return item;
  });
  $('feedHistory').replaceChildren(...items);
}
function draftTurns(){
  const value=$('turnsInput').value;
  const turns=Number(value);
  return /^\d+$/.test(value)&&turns>=1&&turns<=turnLimit?turns:null;
}
function syncTurns(s){
  savedTurns=s.feed_turns;
  turnLimit=s.feed_turn_limit;
  $('turnsInput').max=turnLimit;
  $('feed').textContent=`立即投喂 ${savedTurns} 圈`;
  if(pendingTurns){
    if(savedTurns===pendingTurns.value){
      pendingTurns=null;turnsDirty=false;$('turnsMessage').textContent='已保存投喂圈数。';
    }else if(Date.now()-pendingTurns.sentAt>5000){
      pendingTurns=null;$('turnsMessage').textContent='尚未确认保存，请核对设备的投喂圈数。';
    }
  }
  if(!turnsDirty)$('turnsInput').value=String(savedTurns);
}
function renderDrive(s){
  if(!motorReady)$('state').textContent='电机初始化失败';
  else if(!encoderReady)$('state').textContent='编码器初始化失败';
  else if(s.recovering)$('state').textContent='检测到堵转，已停机准备换向';
  else if(s.running)$('state').textContent='投喂中';
  else $('state').textContent=driveFaults[s.last_result]||'电机已停止';
  const direction=s.direction==='forward'?'与初始方向相反':'初始方向';
  const progress=s.running?` · 已转 ${(s.feed_counts/s.counts_per_turn).toFixed(2)} / ${s.feed_turns} 圈`:'';
  const stalls=s.running&&s.stalls?` · 已检测到堵转 ${s.stalls} 次`:'';
  const reversals=s.running&&s.reversals?` · 已换向 ${s.reversals} 次`:'';
  $('detail').textContent=`PWM ${s.duty}/255（${dutyPercent(s.duty)}） · ${direction}${progress}${stalls}${reversals}${s.button_held?' · 实体按钮按下':''}`;
}
const dutyPercent=value=>(value/255*100).toFixed(1)+'%';
function draftDuty(){const value=$('dutyInput').value;if(!/^\d+$/.test(value))return null;const n=Number(value);return Number.isInteger(n)&&n>=32&&n<=255?n:null;}
function renderDutyDraft(){const value=draftDuty();$('dutyTarget').textContent=value===null?'请输入 32～255 之间的整数':`待设置值：${value} / 255（${dutyPercent(value)}）`;updateButtons();}
function syncDuty(value){deviceDuty=value;$('dutyCurrent').textContent=`设备当前：${value} / 255（${dutyPercent(value)}）`;if(pendingDuty!==null){if(value===pendingDuty){pendingDuty=null;dutyDirty=false;msg(`已应用占空比：${value} / 255（${dutyPercent(value)}）。`);}else if(Date.now()-dutyPendingAt>5000){pendingDuty=null;dutyDirty=true;msg('尚未确认占空比已应用，请核对设备当前值后再操作。');}}if(!dutyDirty&&pendingDuty===null){$('dutyInput').value=String(value);$('dutySlider').value=String(value);}renderDutyDraft();}
function updateButtons(){
  const dutyBusy=pendingDuty!==null, scheduleBusy=pendingSchedule!==null, turnsBusy=pendingTurns!==null;
  const awaitingSettings=commandBusy||dutyBusy||scheduleBusy||turnsBusy;
  $('feed').disabled=!online||!motorReady||!encoderReady||running||buttonHeld||awaitingSettings;
  $('capture').disabled=!cameraReady||!online||pictureBusy;
  $('dutySlider').disabled=$('dutyInput').disabled=!online||!motorReady||commandBusy||dutyBusy;
  $('applyDuty').disabled=$('dutyInput').disabled||awaitingSettings||draftDuty()===null||draftDuty()===deviceDuty;
  $('turnsInput').disabled=!online||!storageReady||turnsBusy;
  $('saveTurns').disabled=$('turnsInput').disabled||running||buttonHeld||awaitingSettings||draftTurns()===null||draftTurns()===savedTurns;
  const scheduleDisabled=!online||!storageReady||scheduleBusy;
  $('scheduleEnabled').disabled=scheduleDisabled||!scheduleRows.length;
  $('addSchedule').disabled=scheduleDisabled||scheduleRows.length>=scheduleLimit;
  for(const {time,remove} of scheduleRows)time.disabled=remove.disabled=scheduleDisabled;
  const draft=draftSchedule();
  $('scheduleValidation').textContent=draft.error||(scheduleLimit&&scheduleRows.length===scheduleLimit?`最多可设置 ${scheduleLimit} 个时间点。`:'');
  $('saveSchedule').disabled=scheduleDisabled||running||buttonHeld||awaitingSettings||Boolean(draft.error)||sameSchedule(draft,savedSchedule);
}
async function api(path, options={}){const controller=new AbortController(), timer=setTimeout(()=>controller.abort(),3500);try{const r=await fetch(path,{...options,cache:'no-store',signal:controller.signal});const data=await r.json();if(!r.ok){const error=new Error(data.error||'请求失败');error.httpStatus=r.status;throw error;}return data;}finally{clearTimeout(timer);}}
async function poll(){
  if(statusBusy)return;
  statusBusy=true;
  try{
    const s=await api('/api/status');
    online=true;lastStatus=Date.now();running=s.running;buttonHeld=s.button_held;cameraReady=s.camera_ready;
    motorReady=s.motor_ready;encoderReady=s.encoder_ready;
    $('cameraState').textContent=s.camera_ready?'相机已就绪':'相机未就绪，电机控制仍可使用';
    renderDrive(s);syncTurns(s);syncSchedule(s);renderHistory(s);syncDuty(s.duty);
  }catch(e){
    online=false;
    $('state').textContent='设备状态读取失败';
    $('detail').textContent='请检查 Wi-Fi、设备供电和网页登录。';
  }finally{statusBusy=false;updateButtons();}
}
async function post(path, body){return api(path,{method:'POST',headers:{'X-Feeder-Control':'1','Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(body)});}
$('dutySlider').oninput=()=>{dutyDirty=true;$('dutyInput').value=$('dutySlider').value;renderDutyDraft();};
$('dutyInput').oninput=()=>{dutyDirty=true;const value=draftDuty();if(value!==null)$('dutySlider').value=String(value);renderDutyDraft();};
$('applyDuty').onclick=async()=>{const value=draftDuty();if(value===null){msg('占空比需要填写 32～255 之间的整数。');return;}if($('applyDuty').disabled)return;commandBusy=true;pendingDuty=value;dutyPendingAt=Date.now();updateButtons();try{await post('/api/duty',{duty:String(value)});if(pendingDuty!==null)msg('占空比设置已提交，等待设备确认。');}catch(e){if(e.httpStatus){pendingDuty=null;dutyDirty=true;msg('占空比设置被拒绝：'+e.message);}else msg('占空比设置结果未确认，正在读取设备当前值。');}finally{commandBusy=false;await poll();}};
$('turnsInput').oninput=()=>{
  turnsDirty=true;
  $('turnsMessage').textContent=draftTurns()===null?`请输入 1～${turnLimit} 之间的整数。`:'';
  updateButtons();
};
$('saveTurns').onclick=async()=>{
  if($('saveTurns').disabled)return;
  const value=draftTurns();
  pendingTurns={value,sentAt:Date.now()};commandBusy=true;updateButtons();
  try{
    await post('/api/turns',{turns:String(value)});
    if(pendingTurns)$('turnsMessage').textContent='正在等待设备确认保存。';
  }catch(e){
    if(e.httpStatus){pendingTurns=null;$('turnsMessage').textContent='投喂圈数保存被拒绝：'+e.message;}
    else $('turnsMessage').textContent='正在确认设备是否已保存圈数。';
  }finally{commandBusy=false;await poll();}
};
$('scheduleEnabled').onchange=scheduleChanged;
$('addSchedule').onclick=()=>{
  if($('addSchedule').disabled)return;
  const time=addScheduleRow('');
  scheduleChanged();
  time.focus();
};
$('saveSchedule').onclick=async()=>{
  if($('saveSchedule').disabled)return;
  const draft=draftSchedule();
  pendingSchedule={...draft,sentAt:Date.now()};commandBusy=true;updateButtons();
  try{
    await post('/api/schedule',{minutes:draft.minutes.join('-'),enabled:draft.enabled?'1':'0'});
    if(pendingSchedule)scheduleMsg('定时设置已提交，等待设备确认。');
  }catch(e){
    if(e.httpStatus){pendingSchedule=null;scheduleMsg('定时设置被拒绝：'+e.message);}
    else scheduleMsg('正在确认设备是否已保存设置。');
  }finally{commandBusy=false;await poll();}
};
$('feed').onclick=async()=>{if($('feed').disabled)return;commandBusy=true;updateButtons();const id=Date.now().toString(36)+'-'+Math.random().toString(36).slice(2,14);try{const r=await post('/api/feed',{request_id:id});msg(r.duplicate?'此指令已经提交，请查看设备状态。':'指令已提交，正在等待设备执行。');}catch(e){msg('未确认执行结果：'+e.message+'。请先查看状态，避免重复喂食。');}finally{commandBusy=false;await poll();}};
$('stop').onclick=async()=>{try{await post('/api/stop',{});msg('停止指令已提交。');}catch(e){msg('停止请求未确认：'+e.message+'。设备仍有本地运行时限。');}await poll();};
async function capture(){if(pictureBusy||!online||!cameraReady)return;pictureBusy=true;updateButtons();try{if(!imageToken){const s=await api('/api/camera-token');imageToken=s.token;imagePort=s.port;}const url=new URL(location.href);url.port=imagePort;url.pathname='/capture';url.search=new URLSearchParams({token:imageToken,t:Date.now()});$('photo').src=url.toString();}catch(e){pictureBusy=false;$('photoTime').textContent='取图失败：'+e.message;updateButtons();}}
$('photo').onload=()=>{pictureBusy=false;$('photoTime').textContent='图片接收时间：'+new Date().toLocaleTimeString();updateButtons();};
$('photo').onerror=()=>{pictureBusy=false;imageToken='';$('photoTime').textContent='图片获取失败，请确认相机已就绪且局域网允许端口 81。';updateButtons();};
$('capture').onclick=capture;setInterval(()=>{if(document.hidden)return;poll();if(Date.now()-lastStatus>5000){online=false;updateButtons();}},1000);setInterval(()=>{if($('auto').checked&&!document.hidden)capture();},2000);document.addEventListener('visibilitychange',()=>{if(!document.hidden)poll();});poll();
</script></html>)HTML";
