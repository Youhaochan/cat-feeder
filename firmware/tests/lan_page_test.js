// Exercise the actual embedded page against a mocked device; no motor or network.
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const header = fs.readFileSync('include/lan_page.h', 'utf8');
const script = header.split('<script>')[1].split('</script>')[0];
const els = {};
for (const id of ['message','state','detail','capture','cameraState','photo','photoTime','stop','auto','dutySlider','dutyInput','dutyCurrent','dutyTarget','applyDuty',
  'feed','turnsInput','turnsMessage','saveTurns','scheduleEnabled','addSchedule','saveSchedule','scheduleCurrent','scheduleClock','scheduleMessage','scheduleValidation','feedCount','stallCount','historyState'])
  els[id] = {textContent:'',disabled:false,checked:false,value:''};
function mockElement(){
  return {children:[],append(...children){children.forEach(child=>{child.parent=this;this.children.push(child);});},
    replaceChildren(...children){this.children=[];this.append(...children);},
    remove(){this.parent.children.splice(this.parent.children.indexOf(this),1);},setAttribute(){},focus(){}};
}
els.feedHistory=mockElement();
els.scheduleTimes=mockElement();
const scheduleTime=index=>els.scheduleTimes.children[index].children[0];
const removeScheduleTime=index=>els.scheduleTimes.children[index].children[1];
assert.match(header,/<button id="feed" disabled>立即投喂<\/button>/);
const calls = [];
let running = false, offline = false, failFeed = false, buttonHeld = false;
let duty = 180, deferDuty = false, queuedDuty = null, rejectDuty = false;
let clockReady = false, storageReady = true, historySaved = true;
let encoderReady = true, recovering = false, direction = 'reverse', lastResult = 'idle';
let turns = 3, queuedTurns = null, feedCounts = 0, reversals = 0, stalls = 0;
let schedule = {minutes:[480],enabled:false}, queuedSchedule = null;
let history = [], feedCount = 0, stallCount = 0;
const context = {
  console, Date, Math, URL, URLSearchParams, AbortController, setTimeout, clearTimeout,
  setInterval:()=>0,
  location:{href:'http://192.168.1.80/'},
  document:{hidden:false,getElementById:id=>els[id],createElement:mockElement,addEventListener:()=>{}},
  fetch:async(path, options={})=>{
    calls.push({path,options});
    if (offline) throw Error('offline');
    let data;
    if (path==='/api/status') data={motor_ready:true,encoder_ready:encoderReady,running,recovering,direction,last_result:lastResult,
      button_held:buttonHeld,camera_ready:true,duty,feed_turns:turns,feed_turn_limit:10,counts_per_turn:22000,feed_counts:feedCounts,reversals,stalls,stall_count:stallCount,
      clock_ready:clockReady,storage_ready:storageReady,history_saved:historySaved,schedule_minutes:schedule.minutes,schedule_limit:8,schedule_enabled:schedule.enabled,feed_count:feedCount,history};
    else if (path==='/api/feed') {if(failFeed)throw Error('response lost');running=true;data={queued:true};}
    else if (path==='/api/stop') {running=false;data={stop_requested:true};}
    else if (path==='/api/camera-token') data={token:'test-image-token',port:81};
    else if (path==='/api/turns') {queuedTurns=Number(options.body.get('turns'));data={queued:true};}
    else if (path==='/api/schedule') {
      const minutes=options.body.get('minutes');
      queuedSchedule={minutes:minutes?minutes.split('-').map(Number):[],enabled:options.body.get('enabled')==='1'};
      data={queued:true};
    }
    else if (path==='/api/duty') {
      if(rejectDuty)return {ok:false,status:400,json:async()=>({error:'Duty rejected'})};
      const requested=Number(options.body.get('duty'));
      if(deferDuty)queuedDuty=requested;else duty=requested;
      data={queued:true};
    }
    else throw Error('Unexpected route '+path);
    return {ok:true,json:async()=>data};
  }
};
vm.createContext(context);
vm.runInContext(script,context);
const settle = async()=>{for(let i=0;i<5;i++)await new Promise(r=>setImmediate(r));};
(async()=>{
  await settle();
  assert(!els.feed.disabled,'online idle device enables feeding');
  assert.equal(els.feed.textContent,'立即投喂 3 圈');
  assert.equal(els.turnsInput.value,'3');
  assert.equal(els.dutyInput.value,'180');
  assert(els.dutyCurrent.textContent.includes('70.6%'));
  assert.equal(scheduleTime(0).value,'08:00');
  assert.match(els.scheduleClock.textContent,/等待网络校时/);
  assert.match(els.historyState.textContent,/暂无投喂记录/);
  assert(els.saveSchedule.disabled,'unchanged schedule needs no save');
  els.scheduleEnabled.checked=true;els.scheduleEnabled.onchange();
  scheduleTime(0).value='18:00';scheduleTime(0).oninput();
  els.addSchedule.onclick();
  assert(els.saveSchedule.disabled,'a new row needs a time');
  scheduleTime(1).value='18:00';scheduleTime(1).oninput();
  assert(els.saveSchedule.disabled,'duplicate times cannot be saved');
  assert.match(els.scheduleValidation.textContent,/只能设置一次/);
  scheduleTime(1).value='08:05';scheduleTime(1).oninput();
  await vm.runInContext('poll()',context);
  assert.equal(scheduleTime(1).value,'08:05','polling preserves an unsubmitted schedule');
  await els.saveSchedule.onclick();
  const scheduleRequest=calls.find(c=>c.path==='/api/schedule');
  assert.equal(scheduleRequest.options.method,'POST');
  assert.equal(scheduleRequest.options.headers['X-Feeder-Control'],'1');
  assert.deepEqual(queuedSchedule,{minutes:[485,1080],enabled:true});
  assert.match(els.scheduleCurrent.textContent,/已关闭/);
  assert.match(els.scheduleMessage.textContent,/等待设备确认/);
  assert(els.feed.disabled && els.saveSchedule.disabled);
  schedule=queuedSchedule;clockReady=true;
  await vm.runInContext('poll()',context);
  assert.match(els.scheduleCurrent.textContent,/每天 08:05、18:00 · 每次 3 圈/);
  assert.equal(scheduleTime(0).value,'08:05','saved times display in chronological order');
  assert.match(els.scheduleClock.textContent,/已同步/);
  assert.match(els.scheduleMessage.textContent,/已保存/);
  assert(!els.feed.disabled);
  els.turnsInput.value='11';els.turnsInput.oninput();
  assert(els.saveTurns.disabled);
  els.turnsInput.value='4';els.turnsInput.oninput();
  await vm.runInContext('poll()',context);
  assert.equal(els.turnsInput.value,'4','polling preserves a draft');
  await els.saveTurns.onclick();
  assert.equal(queuedTurns,4);
  assert(els.feed.disabled && els.saveSchedule.disabled);
  assert.equal(els.feed.textContent,'立即投喂 3 圈','queued is not yet saved');
  turns=queuedTurns;
  await vm.runInContext('poll()',context);
  assert.equal(els.feed.textContent,'立即投喂 4 圈');
  assert.match(els.scheduleCurrent.textContent,/每次 4 圈/);
  assert.match(els.turnsMessage.textContent,/已保存/);
  for(let i=2;i<8;i++)els.addSchedule.onclick();
  assert(els.addSchedule.disabled,'the device limit also applies in the page');
  for(let i=7;i>=1;i--)removeScheduleTime(i).onclick();
  els.scheduleEnabled.checked=false;els.scheduleEnabled.onchange();
  await els.saveSchedule.onclick();
  assert.deepEqual(queuedSchedule,{minutes:[485],enabled:false});
  schedule=queuedSchedule;
  await vm.runInContext('poll()',context);
  removeScheduleTime(0).onclick();
  assert(els.scheduleEnabled.disabled,'an empty schedule cannot be enabled');
  await els.saveSchedule.onclick();
  assert.deepEqual(queuedSchedule,{minutes:[],enabled:false});
  schedule=queuedSchedule;
  history=[
    {time:Date.UTC(2026,10,24,0,5,0)/1000,duration_ms:10000,source:'scheduled',completed:true},
    {time:0,duration_ms:2300,source:'button',completed:false,stalls:null},
    {time:0,duration_ms:4000,source:'web',completed:false,outcome:'stalled',counts:24200,reversals:3,stalls:4}
  ];
  feedCount=22;
  stallCount=12;
  await vm.runInContext('poll()',context);
  assert.match(els.scheduleCurrent.textContent,/已关闭/);
  assert.equal(els.feedCount.textContent,'累计投喂 22 次');
  assert.equal(els.stallCount.textContent,'累计堵转 12 次');
  assert.match(els.feedHistory.children[0].textContent,/08:05:00 · 定时 · 已完成/);
  assert.match(els.feedHistory.children[1].textContent,/时间未同步 · 实体按钮 · 提前停止（2\.3 秒） · 无堵转次数记录/);
  assert.match(els.feedHistory.children[2].textContent,/堵转或无有效编码器信号，已停机 · 已转 1\.10 圈 · 堵转 4 次 · 换向 3 次/);
  storageReady=false;historySaved=false;
  await vm.runInContext('poll()',context);
  assert(els.addSchedule.disabled);
  assert.match(els.historyState.textContent,/未能保存/);
  storageReady=true;historySaved=true;
  await vm.runInContext('poll()',context);

  els.dutySlider.value='200';els.dutySlider.oninput();
  assert.equal(els.dutyInput.value,'200');
  await vm.runInContext('poll()',context);
  assert.equal(els.dutyInput.value,'200','background polling preserves an unsubmitted edit');
  assert.equal(calls.filter(c=>c.path==='/api/duty').length,0,'dragging slider does not send motor commands');
  await els.feed.onclick();
  const request=calls.find(c=>c.path==='/api/feed');
  assert.equal(request.options.method,'POST');
  assert.equal(request.options.headers['X-Feeder-Control'],'1');
  assert(!request.options.body.has('duration_ms') && !request.options.body.has('direction'),'device owns duration and direction');
  assert.equal(els.state.textContent,'投喂中');
  assert.match(els.detail.textContent,/已转 0\.00 \/ 4 圈/);
  assert.match(request.options.body.get('request_id'),/^[a-z0-9_-]+$/);
  assert(running && els.feed.disabled,'running device prevents repeat taps');
  await els.feed.onclick();
  assert.equal(calls.filter(c=>c.path==='/api/feed').length,1);
  recovering=true;
  feedCounts=22000;
  stalls=1;
  await vm.runInContext('poll()',context);
  assert.match(els.state.textContent,/准备换向/);
  assert.match(els.detail.textContent,/已检测到堵转 1 次/);
  assert(els.feed.disabled && els.saveTurns.disabled,'recovery remains busy');
  recovering=false;
  direction='forward';reversals=1;
  await vm.runInContext('poll()',context);
  assert.match(els.detail.textContent,/与初始方向相反 · 已转 1\.00 \/ 4 圈 · 已检测到堵转 1 次 · 已换向 1 次/);

  els.dutyInput.value='220';els.dutyInput.oninput();
  assert.equal(els.dutySlider.value,'220');
  assert(!els.applyDuty.disabled,'speed can be changed while running');
  await els.applyDuty.onclick();
  const dutyRequest=calls.find(c=>c.path==='/api/duty');
  assert.equal(dutyRequest.options.method,'POST');
  assert.equal(dutyRequest.options.headers['X-Feeder-Control'],'1');
  assert.equal(dutyRequest.options.body.get('duty'),'220');
  assert(running,'duty adjustment does not stop/restart the current run');
  assert(els.dutyCurrent.textContent.includes('220 / 255'));
  assert(els.message.textContent.includes('已应用占空比'));
  await els.stop.onclick();
  assert(!running && !els.feed.disabled,'stop can be sent and state refreshed');
  lastResult='stall_failed';
  await vm.runInContext('poll()',context);
  assert.match(els.state.textContent,/堵转或无有效编码器信号/);
  encoderReady=false;
  await vm.runInContext('poll()',context);
  assert(els.feed.disabled && !els.capture.disabled,'encoder failure blocks feeding but leaves camera available');
  encoderReady=true;lastResult='idle';
  buttonHeld=true;
  await vm.runInContext('poll()',context);
  assert(els.feed.disabled);
  await els.feed.onclick();
  assert.equal(calls.filter(c=>c.path==='/api/feed').length,1,'held button blocks feeding');
  buttonHeld=false;
  await vm.runInContext('poll()',context);

  deferDuty=true;
  els.dutySlider.value='32';els.dutySlider.oninput();
  await els.applyDuty.onclick();
  assert.equal(queuedDuty,32);
  assert(!running,'changing a stopped device speed must not start feeding');
  assert(els.dutyCurrent.textContent.includes('220 / 255'),'queued acknowledgement is not treated as an applied setting');
  assert(els.applyDuty.disabled && els.feed.disabled,'wait for duty acknowledgement before feeding');
  duty=queuedDuty;deferDuty=false;
  await vm.runInContext('poll()',context);
  assert(els.dutyCurrent.textContent.includes('12.5%'));
  assert.equal(els.dutyInput.value,'32');
  assert(!els.feed.disabled);
  duty=100;
  await vm.runInContext('poll()',context);
  assert.equal(els.dutySlider.value,'100','serial/other-client speed changes synchronize when not editing');
  const beforeInvalid=calls.filter(c=>c.path==='/api/duty').length;
  for(const invalid of ['31','256','200.5','-1','',' 200']){
    els.dutyInput.value=invalid;els.dutyInput.oninput();
    assert(els.applyDuty.disabled);
    await els.applyDuty.onclick();
  }
  assert.equal(calls.filter(c=>c.path==='/api/duty').length,beforeInvalid);
  rejectDuty=true;
  els.dutyInput.value='180';els.dutyInput.oninput();
  await els.applyDuty.onclick();
  assert(els.message.textContent.includes('被拒绝'));
  assert(els.dutyCurrent.textContent.includes('100 / 255'),'rejected speed does not replace device value');
  assert(!els.dutyInput.disabled);
  rejectDuty=false;

  failFeed=true;
  await els.feed.onclick();
  assert(els.message.textContent.includes('未确认执行结果'));
  assert.equal(calls.filter(c=>c.path==='/api/feed').length,2,'uncertain feed is not automatically retried');
  failFeed=false;
  await els.capture.onclick();
  const image=new URL(els.photo.src);
  assert.equal(image.hostname,'192.168.1.80');
  assert.equal(image.port,'81');
  assert.equal(image.pathname,'/capture');
  assert.equal(image.searchParams.get('token'),'test-image-token');
  els.photo.onload();
  assert(els.photoTime.textContent.includes('图片接收时间'));
  await els.capture.onclick();
  assert.equal(calls.filter(c=>c.path==='/api/camera-token').length,1,'image token reused without resending login password');
  els.photo.onerror();
  assert(els.photoTime.textContent.includes('图片获取失败'));
  await els.capture.onclick();
  assert.equal(calls.filter(c=>c.path==='/api/camera-token').length,2,'failed image refresh renews boot-scoped token');
  els.photo.onload();

  context.location.href='http://catfeeder.local/';
  await els.capture.onclick();
  assert.equal(new URL(els.photo.src).hostname,'catfeeder.local','images follow the hostname used to open the page');
  assert.equal(new URL(els.photo.src).port,'81');
  els.photo.onload();

  offline=true;
  await vm.runInContext('poll()',context);
  assert(els.feed.disabled && els.saveSchedule.disabled,'status failure disables feeding and schedule edits');
  assert(els.dutyInput.disabled && els.applyDuty.disabled,'offline device disables speed changes');
  assert(els.state.textContent.includes('失败'));
  console.log('PASS: turn settings and progress, stall recovery, schedule, history, PWM, camera and offline state');
})().catch(e=>{console.error(e);process.exitCode=1;});
