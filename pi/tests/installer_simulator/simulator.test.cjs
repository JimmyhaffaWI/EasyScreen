// Zero-dependency host regression for the simulation-only installer.
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const {test} = require("node:test");
const assert = require("node:assert/strict");
const html = fs.readFileSync(path.join(__dirname, "index.html"), "utf8");
function script(id) { return html.split('<script id="'+id+'">')[1].split("</script>")[0]; }
const context = vm.createContext({});
vm.runInContext(script("simulation-model"), context);
const sim = context.InstallerSimulation;
const assess = (scenario, mode="computer")=>sim.assess(sim.fixture(scenario,mode));
test("all fixture modes and cases render with sequential steps",()=>{
 for(const mode of ["computer","backup","dual"])for(const s of sim.scenarioList(mode)){
   const r=assess(s.id,mode);
   assert.ok(r.title&&r.guidance,s.id);
   const states=Array.from(r.steps,s=>s.state);
   assert.ok(states.every((v,i)=>v!=="done"||states.slice(0,i).every(x=>x==="done")));
   assert.ok(states.filter(x=>x==="current").length<=1);
   if(mode==="backup")assert.equal(states.length,3);else assert.equal(states.length,7);
 }
});
test("wrong spare, failed cleanup, power and capacity stop before write handoff",()=>{
 for(const id of ["wrong_spare","cleanup_unknown","power_warning","insufficient_space"]){
  const a=assess(id);assert.equal(a.tone,"blocked");assert.ok(!a.completed.includes("handoff"));
 }
});
test("download alone is not verification; mismatch is blocked",()=>{
 for(const m of ["computer","dual","backup"]){
  const a=assess("download_only",m);assert.ok(a.completed.includes("backup"));assert.ok(!a.completed.includes("copy"));
  assert.equal(assess("readback_failed",m).tone,"blocked");
 }
});
test("both copies only permit simulated offline handoff, not completion",()=>{
 const r=assess("prepared");assert.ok(r.completed.includes("copy"));assert.ok(!r.completed.includes("handoff"));assert.match(r.guidance,/S7/);
});
test("backup-only mode ends at verified copies",()=>{
 const r=assess("prepared","backup");assert.equal(r.tone,"complete");assert.equal(r.completed.length,3);assert.equal(sim.fixture("complete","backup"),null);
});
test("offline and restoration states never imply reboot verification",()=>{
 for(const id of ["offline","restoring","restored"]){const r=assess(id);assert.notEqual(r.tone,"complete");assert.ok(!r.completed.includes("reboot"));}
 assert.equal(assess("complete").tone,"complete");assert.match(assess("complete").guidance,/Real S7/);
});
test("interruption always blocks; recovery hint gated by checkpoint",()=>{
 const unknown=assess("interrupted_unknown"),known=assess("interrupted_verified");
 assert.equal(unknown.tone,"blocked");assert.equal(known.tone,"blocked");
 assert.match(unknown.guidance,/missing or unverified/);assert.match(known.guidance,/supervised verification/);
});
test("stale, unknown, malformed and contradictory states fail closed",()=>{
 for(const f of [null,{},sim.fixture("stale","computer"),sim.fixture("invalid","computer"),{...sim.fixture("complete","computer"),version:2},{...sim.fixture("complete","computer"),rebootProof:"yes"},{...sim.fixture("prepared","computer"),phase:"unknown"}]){
 const r=sim.assess(f);assert.equal(r.tone,"blocked");assert.equal(r.completed.length,0);
 }
});
test("every completed-proof flag is required for simulated full completion",()=>{
 const state=sim.fixture("complete","computer");
 for(const k of ["local","original","spare","spareProof","cleanup","power","capacity","archive","copy","originalAbsent","offlineProof","restoreProof","rebootProof","checkpoint"]){
  const r=sim.assess({...state,[k]:false});assert.notEqual(r.tone,"complete",k);
 }
});
test("refresh renders same evidence without advancing or mutating fixture",()=>{
 const f=sim.fixture("prepared","computer"),before=JSON.stringify(f);
 assert.equal(JSON.stringify(sim.assess(f)),JSON.stringify(sim.assess(f)));assert.equal(JSON.stringify(f),before);
});
test("standalone page has no connectivity or device privileges",()=>{
 assert.match(html,/connect-src 'none'/);assert.match(html,/form-action 'none'/);assert.match(html,/SIMULATION ONLY/);
 assert.doesNotMatch(html,/<(?:iframe|form|input|link)\b|<script[^>]+src=|https?:\/\/|fetch\s*\(|XMLHttpRequest|WebSocket|navigator\.(?:usb|serial)|localStorage|\/api\//i);
});
// Render the actual page script against a small DOM double; no browser/device APIs.
test("UI scenario selection and refresh use only the fixture state",()=>{
 class Element {constructor(tag){this.tag=tag;this.value="";this.dataset={};this.children=[];this.handlers={};this.textContent="";}
  append(...items){this.children.push(...items)} replaceChildren(...items){this.children=items}
  setAttribute(){} addEventListener(event,fn){this.handlers[event]=fn}
 }
 const nodes={};for(const id of ["workflow","scenario","status","heading","description","guidance","steps","evidence","technical","refresh"])nodes[id]=new Element("div");
 nodes.workflow.value="computer";
 const ui=vm.createContext({document:{getElementById:id=>nodes[id],createElement:tag=>new Element(tag)}});
 vm.runInContext(script("simulation-model"),ui);vm.runInContext(script("simulation-ui"),ui);
 assert.match(nodes.heading.textContent,/Identify/);
 nodes.scenario.value="readback_failed";nodes.scenario.handlers.change();assert.match(nodes.heading.textContent,/did not match/);
 const before=nodes.technical.textContent;nodes.refresh.handlers.click();assert.equal(nodes.technical.textContent,before);
 nodes.workflow.value="backup";nodes.workflow.handlers.change();nodes.scenario.value="prepared";nodes.scenario.handlers.change();
 assert.match(nodes.heading.textContent,/backup checks passed/);assert.equal(nodes.steps.children.length,3);
});
