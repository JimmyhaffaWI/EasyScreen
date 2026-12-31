"""Exercise the self-contained installer's actual DOM and serial reply handlers.
No firmware images or USB hardware needed. Uses Chromium/Chrome in headless mode.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent
BOARDS = {}
for board in ("cyd", "t4s3", "crowpanel", "spotter"):
    conf = json.loads((ROOT / board / "tools/board.json").read_text())
    BOARDS[board] = {"ds1": bool(conf.get("ds1")), "realTime": "", "demoTime": ""}
    if conf.get("themes"):
        BOARDS[board]["themes"] = [{"name": theme["name"], "realTime": "", "demoTime": ""}
                                   for theme in conf["themes"]]
    # The CrowPanel publishes one all-in-one image now. The page still handles separate looks, and a
    # connected single-look build, so the test keeps a stand-in list of them.
    if board == "crowpanel":
        BOARDS[board]["themes"] = [{"name": n, "realTime": "", "demoTime": ""}
                                   for n in ("Strata", "Classic", "Uniden", "Horizon")]

TEST = r"""
(async () => {
  const result = document.createElement("pre"); result.id = "testResult"; document.body.appendChild(result);
  function check(ok, label) { if (!ok) throw Error(label); }
  const shown = k => [...document.querySelectorAll('#setBody [data-cap="'+k+'"]')].some(e => !e.hidden && getComputedStyle(e).display !== "none");
  const writes = [];
  const reply = (extra = "") => onReply("@CFG bright=3 info=0 layout=0 link=1 acol=0,1,2,3,4,5,6 " + extra);
  function connectFake(id, mode="real", extra="") {
    resetSettingsConnection(); writer={write: bytes => {writes.push(new TextDecoder().decode(bytes));}};
    onReply("@VER version=1.5.10 mode="+mode+" board="+id);
    ["@B 0 5%","@B 1 15%","@L 0 Normal","@C 0 Red","@C 1 Blue","@A 0 X band","@A 1 Clear text","@I 0 Speed","@I 1 Voltage","@END list"].forEach(onReply);
    reply(extra);
  }
  function pick(b, look) { selectBoard(b); if (BOARDS[b].themes) document.querySelector('.thb[data-bd="'+b+'"][data-th="'+BOARDS[b].themes.findIndex(t=>t.name===look)+'"]').click(); }
  try {
    check($("setBody").hidden, "initial selection");
    for (const look of ["Strata","Classic","Uniden","Horizon"]) {
      pick("crowpanel",look);
      const visible = [...document.querySelectorAll(".thmset")].filter(e => !e.hidden && getComputedStyle(e).display!=="none");
      check(visible.length===1 && visible[0].dataset.bd==="crowpanel" &&
            +visible[0].dataset.th===BOARDS.crowpanel.themes.findIndex(t=>t.name===look),
            "CrowPanel gallery selection "+look);
    }
    pick("cyd","Strata");
    check([...document.querySelectorAll('.thmset[data-bd="crowpanel"]')].every(e=>e.hidden),
          "CrowPanel galleries hidden on other boards");
    const expected = {
      cyd: {Uniden:"info ibmatch colsrc frame acol btns",Classic:"info ibmatch colsrc frame acol btns",Nexus:"info ibmatch colsrc frame acol btns",Redline:"info ibmatch btns","Valentine One":"btns",Scope:"btns",Horizon:"btns",Strata:"btns"},
      t4s3: {Uniden:"colsrc frame acol",Classic:"colsrc frame acol",Nexus:"colsrc frame acol",Redline:"","Valentine One":"",Scope:"",Horizon:"",Strata:""},
      crowpanel:{Strata:"layout",Classic:"layout",Uniden:"layout",Horizon:"layout"}
    };
    let count=0;
    for (const b of Object.keys(expected)) {
      const looks = BOARDS[b].themes?.map(t=>t.name) || ["Strata"];
      check(looks.length === Object.keys(expected[b]).length, "catalog coverage "+b);
      for (const look of looks) {
        pick(b,look); count++;
        const keys = (b==="cyd"?"bright layout link calib ":b==="t4s3"?"bpct orient hud link ":"bright link ")+expected[b][look];
        for (const k of ["bright","bpct","layout","orient","hud","link","calib","info","ibmatch","colsrc","frame","acol","btns"])
          check(shown(k)===keys.trim().split(/ +/).includes(k), b+" "+look+" "+k);
        check($("setBody").disabled, "preview disabled");
        if (b === "crowpanel") {
          const tip = $("setTips").textContent;
          check(tip.includes("Wi-Fi setup") && tip.includes("Software update"), "CrowPanel connection/update tips "+look);
          if (look === "Strata") check(tip.includes("Vehicle branding") && tip.includes("RTC status"), "CrowPanel Strata settings tips");
          if (look === "Uniden") check(tip.includes("Scanning bar") && tip.includes("Information panel"), "CrowPanel Uniden settings tips");
          if (look === "Horizon") check(tip.includes("Landscape scene"), "CrowPanel Horizon scene tip");
        }
      }
    }
    for (const [b, profiles] of Object.entries(expected)) {
      for (const look of Object.keys(profiles)) {
        const id = b === "cyd" ? Object.keys(CYD_IDS).find(id => CYD_IDS[id] === look) : b === "t4s3" ? b : Object.keys(CROW_IDS).find(id => CROW_IDS[id] === look);
        const extra = b === "cyd" ? "colsrc=1 frame=1 ibmatch=0 btns=1" : b === "t4s3" ? "bpct=65 orient=2 hud=0 colsrc=1 frame=1" : "ui=lvgl-experimental";
        for (const mode of ["real","demo"]) {
          connectFake(id,mode,extra);
          if (b === "t4s3") { pick(b,look); $("bConfirmLook").click(); }
          check(selectedLook()===look && !$("setBody").disabled, b+" "+look+" "+mode+" matched");
          check(canSet(b==="t4s3"?"bpct":"bright"), "brightness available");
          check(canSet("frame") === profiles[look].includes("frame"), "palette capability");
          check(canSet("calib") === (b==="cyd"), "calibration capability");
          check($("bFind").hidden === (mode==="demo"), "detector action mode");
        }
      }
    }
    connectFake("cyd_strata","real","colsrc=0 frame=1 ibmatch=1 btns=1");
    check(selectedLook()==="Strata" && !$("setBody").disabled, "auto-identify CYD Strata");
    check(!shown("info") && !shown("frame") && shown("btns"), "Strata controls");
    setValue("frame",2); check(!writes.length,"unsupported write blocked");
    setValue("btns",0); check(writes.pop()==="!set btns 0\n","supported command");
    pick("cyd","Horizon"); check($("setBody").disabled,"look mismatch locks");
    setValue("bright",1); check(!writes.length,"mismatch blocks even common writes");
    pick("cyd","Strata"); check(!$("setBody").disabled,"switch back restores saved values");
    connectFake("cyd_nexus","real","colsrc=0 frame=1 ibmatch=1 btns=1");
    check(selectedLook()==="Nexus","Nexus detection");
    check($("sFrame").disabled && $("sInfo").disabled,"dependent controls locked");
    reply("colsrc=1 frame=1 ibmatch=0 btns=1");
    check(!$("sFrame").disabled && !$("sInfo").disabled,"dependent controls enabled");
    setValue("info",1); check(writes.pop()==="!set info 1\n","info command");
    connectFake("t4s3","real","bpct=65 orient=2 hud=0 colsrc=1 frame=1");
    pick("t4s3","Strata"); check($("setBody").disabled && !$("confirmLookRow").hidden,"LilyGO confirmation required");
    $("bConfirmLook").click(); check(!$("setBody").disabled && $("sBright").value==="65","LilyGO slider reads actual percent");
    setValue("bpct",72); check(writes.pop()==="!set bpct 72\n","percent command");
    pick("t4s3","Uniden"); check($("setBody").disabled,"LilyGO change requires fresh confirmation");
    $("bConfirmLook").click(); check(shown("frame"),"Uniden colors");
    connectFake("crowpanel_strata","real","ui=lvgl-experimental");
    check(!$("setBody").disabled && shown("bright") && shown("layout") && canSet("layout") && !shown("calib") && !shown("btns"),"CrowPanel native controls");
    connectFake("crowpanel_classic","real","ui=lvgl-experimental");
    check(selectedLook()==="Classic"&&shown("layout")&&canSet("layout")&&!shown("calib"),"CrowPanel Classic controls");
    setValue("layout",0);check(writes.pop()==="!set layout 0\n","Classic layout command");
    pick("crowpanel","Uniden");check($("setBody").disabled,"CrowPanel theme mismatch blocked");
    connectFake("crowpanel_uniden","demo","ui=lvgl-experimental");
    check(selectedLook()==="Uniden"&&shown("layout")&&$("bFind").hidden,"CrowPanel Uniden controls");
    connectFake("crowpanel_horizon","real","ui=lvgl-experimental");
    check(selectedLook()==="Horizon"&&canSet("bright")&&shown("link")&&shown("layout")&&canSet("layout")&&!shown("btns"),"CrowPanel Horizon controls");
    connectFake("crowpanel_strata","real","colsrc=0 frame=1 ibmatch=0 btns=1");
    check($("setBody").disabled,"older CrowPanel UI not assumed compatible");
    selectBoard("cyd"); $("fwPrev").checked=true; selectBoard("crowpanel");
    check($("fwPrevRow").hidden&&!$("fwPrev").checked,"no previous release on CrowPanel");
    selectBoard("cyd"); check(!$("fwPrevRow").hidden,"previous release kept on CYD");
    BOARDS.crowpanel.allInOne=true;
    connectFake("crowpanel_all","real","ui=lvgl-experimental");
    check(selectedLook()==="All-in-one"&&!$("setBody").disabled&&shown("layout")&&canSet("layout"),"CrowPanel all-in-one controls");
    connectFake("crowpanel_classic","real","ui=lvgl-experimental");
    check(selectedLook()==="Classic"&&!$("setBody").disabled,"older single-look CrowPanel still adjustable");
    delete BOARDS.crowpanel.allInOne;
    connectFake("cyd","demo","colsrc=0 frame=1 ibmatch=1 btns=1");
    check($("bFind").hidden,"demo find detector hidden");
    resetSettingsConnection(); check($("setBody").disabled,"disconnect locks settings");
    setValue("bright",1); check(!writes.length,"disconnected write blocked");
    connectFake("cyd_unknown"); check($("setBody").disabled,"unknown firmware locks settings");
    connectFake("cyd","real","colsrc=1");
    check(!shown("frame") && !shown("btns") && !canSet("frame"), "missing firmware settings never inferred");
    // The flashed look's own settings, listed by the display itself.
    writes.length=0; connectFake("cyd_scope","real","btns=1 opts=1");
    check(writes.includes("!opts\n"),"options requested");
    ["@OPT phos 1 Phosphor|Green|Cyan|White|Night","@OPT speed 1 Speed|Off|On","@END opts"].forEach(onReply);
    check(!$("gOpts").hidden && $("opt_phos").value==="1" && $("opt_phos").options.length===4,"options shown with current values");
    check($("setDeviceTips").hidden,"no adjust-on-display tip beside the options");
    writes.length=0; $("opt_phos").value="3"; $("opt_phos").onchange();
    check(writes.pop()==="!opt phos 3\n","option command");
    pick("cyd","Horizon"); check($("gOpts").hidden && $("setBody").disabled,"another look hides the options");
    writes.length=0; connectFake("cyd_strata","real","btns=1 opts=1");
    ["@TXT model Model name|Charger","@END opts"].forEach(onReply);
    check($("opt_model").value==="Charger","text option");
    writes.length=0; $("opt_model").value="Ram \u00e9 1500"; $("opt_model").onchange();
    check(writes.pop()==="!opt model Ram  1500\n","text option keeps plain characters only");
    writes.length=0; connectFake("cyd_classic","real","btns=1");
    check($("gOpts").hidden && !writes.includes("!opts\n") && !$("opt_model"),"older or plain firmware: no options, none asked for");
    check(wrongDisplay("t4s3_scope","crowpanel")&&wrongDisplay("crowpanel_all","t4s3"),"wrong board refused");
    check(!wrongDisplay("crowpanel_classic","crowpanel")&&!wrongDisplay("cyd_nexus","cyd")&&!wrongDisplay("","t4s3")&&!wrongDisplay("spotter","cyd"),"right or unknown board allowed");
    const fakePort = text => { let closed = false; return {
      async open(){}, async setSignals(){}, async close(){ closed = true; }, isClosed: () => closed,
      readable: new ReadableStream({start(c){ if (text) c.enqueue(new TextEncoder().encode(text)); }}),
      writable: new WritableStream() }; };
    const talking = fakePort("boot noise\n@VER version=1.5.24 build=x mode=real board=crowpanel_all menu=0\n");
    check(await probeBoard(talking) === "crowpanel_all" && talking.isClosed(), "board asked and port released");
    const silent = fakePort("");
    check(await probeBoard(silent, 100) === "" && silent.isClosed(), "blank display gives no answer");
    result.textContent = "PASS: "+count+" board/look combinations and serial regressions";
  } catch(e) { result.textContent = "FAIL: "+e.stack; }
})();
"""

def main():
    chrome = os.environ.get("CHROME") or next((p for n in ("chromium", "google-chrome", "chromium-browser") if (p := shutil.which(n))), None)
    if not chrome:
        raise SystemExit("Chromium/Chrome is required (or set CHROME)")
    page = (ROOT / "tools/tool_template.html").read_text()
    buttons = "".join(f'<button class="bdb" data-bd="{b}">{b}</button>' for b in BOARDS if b != "spotter")
    looks = "".join(f'<button class="thb" data-bd="{b}" data-th="{i}">{t["name"]}</button>'
                    for b, c in BOARDS.items() for i, t in enumerate(c.get("themes", [])))
    # The catalog test separately verifies actual embedded PNG bytes; this DOM
    # fixture checks that the installer's selection handler reveals only one set.
    galleries = "".join(f'<div class="thmset" data-bd="crowpanel" data-th="{i}" hidden>How it looks</div>'
                        for i, t in enumerate(BOARDS["crowpanel"]["themes"]))
    page = (page.replace("__FW__", "{}").replace("__BOARDS__", json.dumps(BOARDS))
            .replace("__BOARD_BUTTONS__", buttons).replace("__BOARD_INFO__", looks + galleries)
            .replace("__VERSION__", "test").replace("__PI_BRANCH__", "main"))
    # The file remains self-contained; inject tests after the normal script.
    page = page.replace("</body>", "<script>" + TEST + "</script></body>")
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "installer.html"
        path.write_text(page)
        proc = subprocess.run([chrome, "--headless", "--no-sandbox", "--disable-gpu",
                               "--disable-dev-shm-usage", "--no-first-run", "--dump-dom",
                               "--virtual-time-budget=3000", "--user-data-dir=" + tmp + "/profile",
                               path.as_uri()], capture_output=True, text=True, timeout=60)
        import re
        match = re.search(r'<pre id="testResult">(.*?)</pre>', proc.stdout, re.S)
        if not match or not match[1].startswith("PASS:"):
            raise SystemExit(match[1] if match else "Installer test did not run: " + proc.stderr[-3000:])
        print(match[1])

if __name__ == "__main__":
    main()

