import {cleanName,backupName,packSession,unpackSession} from "./sessionfile.js";
import {listLocals,identifyLocal,saveLocalName,refreshLocal} from "./localnames.js";
import {decorate,scene} from "./vista.js";
import {localCopy} from "./persistence.js";
import {canSaveFile, canPickFolder as canWrite, diskName, diskTypes, diskFiles,
        openDisk, newInFolder, prepareLocal, commitLocal, chooseBrowser, commitBrowser,
        readBytes, fingerprint} from "./sync.js";
const $=s=>document.getElementById(s);
const {source,mode}=$("options").elements;
const paths={
 fill:"M3 3h18v18H3zM3 8h18M7 5.5h.5M10 5.5h.5",
 keys:"M2 5h20v14H2zM5 9h.5M9 9h.5M13 9h.5M17 9h.5M5 12h.5M9 12h.5M13 12h.5M17 12h.5M8 15h8",
 sync:"M4 10a8 8 0 0 1 14-4l2 3m0-6v6h-6M20 14a8 8 0 0 1-14 4l-2-3m0 6v-6h6",
 restart:"M4 10a8 8 0 1 1 0 5M4 4v6h6",exit:"M11 4H4v16h7m-1-8h11m-5-5 5 5-5 5",
 play:"M5 2v20l16-10z",install:"M12 2v12m-5-5 5 5 5-5M5 12H3v9h18v-9h-2M6 17h2",
 help:"M9 9a3 3 0 1 1 5 2l-2 2v1M12 17v.5M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0Z",
 home:"m2 11 10-9 10 9M5 9v12h5v-7h4v7h5V9",save:"M3 3h15l3 3v15H3ZM7 3v6h9V3M7 21v-8h10v8",
 screen:"M2 4h20v13H2Zm10 13v4m-5 0h10",expand:"M3 9V3h6m6 0h6v6m0 6v6h-6m-6 0H3v-6",up:"m5 16 7-8 7 8",
 down:"m5 8 7 8 7-8",x:"M5 5l14 14M19 5 5 19",download:"M12 3v13m-6-6 6 6 6-6M4 16v5h16v-5",
 open:"M2 7V4h7l3 3h9v4M2 7v13h17l3-10H6l-4 10",trash:"M3 6h18M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7m4 0v7",
 check:"M3 13l6 6 12-14",menu:"M3 6h18M3 12h18M3 18h18",back:"M10 4l-8 8 8 8M2 12h20"
};
const pictures={
 cd:[["#8795cb","M6 1h8v1h2v1h2v2h1v2h1v6h-1v2h-1v2h-2v1h-2v1H6v-1H4v-1H2v-2H1v-2H0V7h1V5h1V3h2V2h2z"],["#c2cdf5","M6 1h8v1h2v1h2v2h1v7h-1v3h-2v1h-2v1H6v-1H4v-1H2v-2H1V6h1V4h2V2h2z"],["#ecfcff","M6 1h5L9 7 3 4h1V2h2zm6 11 6 2-4 3h-3z"],["#82e1ce","M1 7h6v2H1zm11 2 6-5 1 3-6 3z"],["#e397d9","m2 13 6-3 1 2-4 4zM13 8l2-5h2l1 2z"],["#ffec88","M2 11h5v1l-5 2zM12 7l2-5 2 1z"],["#7a7eb4","M8 6h4v1h1v1h1v4h-1v1h-1v1H8v-1H7v-1H6V8h1V7h1z"],["#fff","M8 7h4v1h1v4h-1v1H8v-1H7V8h1z"],["#232347","M9 8h2v1h1v2h-1v1H9v-1H8V9h1z"]],
 disk:[["#5459ab","M1 1h15v1h1v1h1v1h1v15H1z"],["#9396ff","M1 1h15v1h1v1h1v1h1v12H1z"],["#6971d8","M2 2h14v1h1v1h1v14H2z"],["#303669","M5 1h10v7H5zM4 10h12v9H4z"],["#b5c5e8","M6 1h8v6H6z"],["#49507b","M11 2h2v4h-2z"],["#fcf0d8","M5 11h10v7H5z"],["#ef978f","M5 11h10v2H5z"],["#7b83ad","M6 14h8v1H6zm0 2h6v1H6z"],["#c9cbff","M2 16h1v1H2zm15 0h1v1h-1z"]],
 folder:[["#be6f40","M0 4h8v1h2v1h9v11H1v-1H0z"],["#f6aa48","M0 3h8v1h2v1h9v10H0z"],["#fff0b7","M2 6h15v6H2z"],["#d78449","M2 8h18v4h-1v5H1v-5h1z"],["#ffd876","M3 8h17v3h-1v3h-1v2H1v-3h1v-3h1z"],["#fff1a8","M3 8h17v1H3zM0 3h8v1H0z"],["#efab4b","M3 14h14v2H3z"]]
};
function icon(id) {
 const a=document.createElement("i");a.setAttribute("aria-hidden","true");
 a.innerHTML=pictures[id]?
   '<svg viewBox="0 0 20 20" shape-rendering="crispEdges">'+pictures[id].map(([color,d])=>'<path fill="'+color+'" d="'+d+'"/>').join("")+'</svg>':
   '<svg viewBox="0 0 24 24" fill="'+(id==="play"?"currentColor":"none")+'" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round" stroke-width="1.8"><path d="'+paths[id]+'"/></svg>';
 return a;
}
document.querySelectorAll("[data-icon]").forEach(i=>i.replaceWith(icon(i.dataset.icon)));
decorate();
const modal=$("controls"),content=$("content");

let selected=[],boot=null,machine=null,job=false,refreshId=0;
function note(el,msg,error=false){
 el.textContent=msg;el.hidden=!msg;el.classList.toggle("error",error);
}
function message(msg,error=false){note(modal.open?$("info"):$("message"),msg,error);}
function problem(e){
 if (e.name==="NotReadableError"){message("The file changed or cannot be read. Select the disk again.",true);return;}
 if (e.name==="AbortError") {message("Canceled.");return;}
 message(e.name==="QuotaExceededError"?"Browser storage is full. Download the disk or save it to a folder.":e.message||"Could not complete this operation.",true);
}
function buttonsDisabled(value){
 for(const b of modal.querySelectorAll("button,select,input")) b.disabled=value;
 $("tools").inert=value;
 $("options").inert=value;
}
let originButton=null,jobButton=null;
function focusLanding(preferred){
 if(!machine&&!boot&&!modal.open&&!$("options").inert){
   const target=preferred?.isConnected&&preferred.getClientRects().length&&
     $("options").contains(preferred)&&!preferred.disabled?preferred:$("launch");
   target.focus({preventScroll:true});
 }
}
async function run(fn){
 if(job)return;
 jobButton=document.activeElement;
 job=true;buttonsDisabled(true);
 try {await fn();}catch(e){problem(e);}
 finally{
   job=false;buttonsDisabled(false);
   if(modal.open){
     if(document.activeElement===modal||!modal.contains(document.activeElement))$("close").focus({preventScroll:true});
   }else if(document.activeElement===document.body){
     focusLanding($("options").contains(jobButton)?jobButton:originButton);
   }
   jobButton=null;
 }
}
function radioValue(k){
 try{return localStorage.getItem("TempleOS.launch."+k);}catch{return null;}
}
let scalePreference=radioValue("scale")==="native"?"native":"fit";
function setMode(value){
 mode.value=value==="window"?"window":"original";
 try{localStorage.setItem("TempleOS.launch.display",mode.value);}catch{}
 layout();
}
mode.value=radioValue("display")==="window"?"window":"original";
function showSource(){
 $("landing").classList.toggle("expanded",source.value!=="live");
 $("launchText").textContent=source.value==="file"&&!selected.length&&!activeSession?.handle?"Choose disk file":"Launch TempleOS";
 $("sourceHint").hidden=source.value!=="live";
 $("install").hidden=$("linkRule").hidden=false;
 for(const v of ["browser","file"])$(v).hidden=source.value!==v;
 $("trust").hidden=source.value==="live";
 $("message").hidden=true;
 const id=++refreshId;
 if(source.value==="browser"&&!machine){
   $("stored").textContent="Checking this browser…";
   $("manage").hidden=true;
   getSave().then(v=>{
     if(id!==refreshId)return;
     $("stored").textContent=v?stamp(v):"Install a disk to save it in this browser.";
     $("manage").hidden=!v;
     $("launchText").textContent=v?"Launch TempleOS":"Install to disk";
     $("trust").hidden=!v;
     $("install").hidden=!v;$("linkRule").hidden=!v;
   },()=>{if(id===refreshId)$("stored").textContent="Browser storage unavailable.";});
 }
}
function stamp(v){return "Saved "+new Date(v.time).toLocaleString(undefined,{dateStyle:"medium",timeStyle:"short"});}
function dialog(title){
 cancelHold();
 $("heading").textContent=title;content.replaceChildren();note($("info"),"");
 if(!modal.open){
   originButton=machine?null:(jobButton||document.activeElement);
   machine?.api.overlay(true);modal.showModal();
 }else if(!job)$("close").focus({preventScroll:true});
 modal.scrollTop=0;
}
function text(line){
 const p=document.createElement("p");p.textContent=line;content.append(p);
}
function action(label,symbol,handler,style=""){
 const b=document.createElement("button");b.append(icon(symbol),document.createTextNode(label));b.className=style;
 b.onclick=()=>run(handler);content.append(b);return b;
}
function close(){
 modal.close();
 // The native close event is deferred. Resume input and move focus back
 // synchronously so the very first character after dismissing a menu arrives.
 if(machine){machine.api.overlay(false);machine.frame.contentWindow.focus();}
 else focusLanding(originButton);
}
modal.oncancel=e=>{e.preventDefault();if(!job)close();};
$("close").onclick=close;
modal.onclick=e=>{
 if(e.target===modal&&!job){
   const r=modal.getBoundingClientRect();
   if(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)close();
 }
};
function guide(){
 dialog("Quick guide");
 for(const [title,body] of [
   ["First time here?","Choose Live CD and launch. Try 6*7; at the prompt, or select Guided tour before launch."],
   ["Keep your work","Enter a name for a fresh session. Save your files in TempleOS, then use Session → Sync & end session. Pick the name here to resume."],
   ["Disks and backups","Browser disks stay in this profile. Local disks use .tvol files. Back up saves a .tsession with the name and disk. Restore creates a separate copy."],
   ["Full screen","The button fills your tab. Press F11 for the entire display. Tap Esc in TempleOS or hold it for Menu. The optional local add-on can toggle the browser window in one click."],
   ["Display and keys","Original keeps the 640 × 480, 16-color display. Fit window changes the resolution. Keys sends function keys and Escape directly. Alt+Shift+O toggles the toolbar."]
 ]){
   const section=document.createElement("section"),heading=document.createElement("strong");
   heading.textContent=title;section.append(heading);content.append(section);
   const p=document.createElement("p");p.textContent=body;section.append(p);
 }
 action("Back to launcher","back",close);
}
function layout(){
 const frame=boot?.frame||machine?.frame;
 if(!frame)return;
 const box=$("viewport"),w=box.clientWidth||640,h=box.clientHeight||480;
 const original=mode.value==="original";
 const width=original?640:Math.min(4096,Math.max(640,w));
 const height=original?480:Math.min(4096,Math.max(480,h));
 const factor=Math.min(w/width,h/height,original&&scalePreference==="native"?1:Infinity);
 frame.style.width=width+"px";frame.style.height=height+"px";
 frame.style.transform="scale("+factor+")";
 $("resolution").textContent=width+" × "+height;
}
new ResizeObserver(layout).observe($("viewport"));
function display(){
 dialog("Display");
 text("Original keeps TempleOS at 640 × 480 with its 16-color palette. The browser can enlarge those same pixels without changing the guest resolution.");
 for(const [label,value,scale] of [["Original · Scale to fit","original","fit"],["Original · 1:1 pixels","original","native"],["Fit window · Adaptive resolution","window",null]]){
   const active=mode.value===value&&(!scale||scalePreference===scale);
   action(label,active?"check":"screen",()=>{
     if(scale)scalePreference=scale;
     if(scale)try{localStorage.setItem("TempleOS.launch.scale",scale);}catch{}
     setMode(value);close();
   },active?"selected":"").setAttribute("aria-pressed",String(active));
 }
 if(!windowFull && !nativeFull() && document.fullscreenEnabled &&
    document.documentElement.dataset.templeWindow!=="ready"){
   action("Website fullscreen · Esc may exit","expand",async()=>{
     close();
     try{await document.documentElement.requestFullscreen({navigationUI:"hide"});}
     catch{if(machine&&!nativeFull())expandTab();}
   }).id="websiteFull";
   text("This hides browser bars on supported devices. Use the on-screen Esc key in this mode. For keyboard controls, use F11.");
 }
}
// F11 is owned by the browser. Its window mode and the page Fullscreen
// API can change independently, including while a guest is restarting.
const windowMode=matchMedia("(display-mode: fullscreen)");
let windowFull=false,windowPending=0;
const nativeFull=()=>!!document.fullscreenElement;
const filled=()=>$("session").classList.contains("filled");
const immersive=()=>filled()||nativeFull()||windowFull;
function displayButtons(){
 const full=nativeFull()||windowFull;
 const helper=document.documentElement.dataset.templeWindow==="ready";
 const label=windowFull&&!helper?"Exit with F11":full?"Exit full screen":"Full screen";
 const button=$("expand");
 button.querySelector("span").textContent=label;
 const tabOnly=!full&&!helper;
 button.title=tabOnly?"Fill the tab and keep Esc in TempleOS. Press F11 to hide browser bars.":label;
 $("fullKey").hidden=!tabOnly;
 $("fill").hidden=tabOnly;
 button.setAttribute("aria-label",label);
 button.setAttribute("aria-pressed",String(full));
 $("escape").hidden=!immersive();
 $("floatingEsc").hidden=!nativeFull()||$("session").dataset.escape==="locked";
 $("fill").setAttribute("aria-pressed",String($("tools").hidden));
}
function toolbar(hide){
 $("tools").hidden=hide;$("peek").hidden=!hide;$("reveal").hidden=!hide;
 displayButtons();
 if(!modal.open)machine?.frame.contentWindow.focus();
}
function fillTab(on,notify=true){
 cancelHold();
 $("session").classList.toggle("filled",on);
 toolbar(on);
 if(on&&notify)toast("Tap Esc for TempleOS · Hold Esc for the menu · F11 for full screen",4200);
 else $("toast").hidden=true;
}
function expandTab(){
 // A website fullscreen request can consume the first Escape before
 // the guest sees it. Remain in the page until the user presses F11.
 fillTab(true,false);
 toast("Tab filled. Press F11 to hide the browser bars. Tap Esc in TempleOS or hold it for Menu.",4700);
}
function hideTools(){
 if(nativeFull()||windowFull)toolbar(true);
 else fillTab(true);
}
$("fill").onclick=hideTools;
$("reveal").onclick=()=>fillTab(false,false);
function syncWindow(){
 if(nativeFull())return;
 // Matching a monitor's dimensions alone is also common in borderless
 // windows, mobile browsers and frames. Only use the browser's mode.
 const full=windowMode.matches;
 if(full===windowFull)return;
 windowFull=full;
 if(!machine)return;
 fillTab(full,false);
 if(full)toast("Tap Esc in TempleOS · Hold Esc for the menu · F11 to exit",4200);
}
windowMode.addEventListener("change",()=>requestAnimationFrame(syncWindow));
window.addEventListener("resize",()=>requestAnimationFrame(syncWindow));
document.addEventListener("temple-window-changed",()=>{
 clearTimeout(windowPending);
 syncWindow();
 setTimeout(syncWindow,350);
});
document.addEventListener("temple-window-error",()=>{
 clearTimeout(windowPending);
 if(!machine)return;
 if(!windowFull)fillTab(true,false);
 toast(windowFull?"Press F11 to leave full screen.":"Press F11 to fill the screen. Hold Esc for the menu.");
});
let toastTimer, lockAttempt=0;
function toast(msg,delay=5000){
 clearTimeout(toastTimer);
 note($("toast"),msg);
 toastTimer=setTimeout(()=>{$("toast").hidden=true;},delay);
}
// The guest owns the Shift+F2 dialog. Never overlap an in-flight restore,
// export or delete with a second disk action or disposal in the host.
$("tools").addEventListener("click",e=>{
 if(!machine || !e.target.closest("#home,#keys,#disks,#screen,#keyboard"))return;
 if(!machine.frame.contentDocument.querySelector("#drive[open]"))return;
 e.preventDefault();e.stopImmediatePropagation();
 machine.frame.contentWindow.focus();
 toast("Close the Shift+F2 drive menu first.");
},true);
// Only an explicit button press requests the phone keyboard. Canvas taps
// continue to belong entirely to the guest.
function addKeyboardButton(){
 const button=document.createElement("button");
 button.id="keyboard";
 button.textContent="Keyboard";
 $("keys").before(button);
 button.onclick=()=>{
   if(!machine || modal.open || boot)return;
   const {api}=machine;
   // Mobile browsers require a focused editing host. Keep it out of the
   // layout and remove it as soon as focus goes back to the desktop.
   const ime=document.createElement("span");
   ime.contentEditable="plaintext-only";
   ime.inputMode="text";
   ime.enterKeyHint="enter";
   ime.autocapitalize="off";
   ime.spellcheck=false;
   ime.setAttribute("autocorrect","off");
   ime.tabIndex=-1;
   ime.style.cssText="position:fixed;top:0;left:0;opacity:0;pointer-events:none;font-size:16px";
   function reset(){
     // Leave a character for Android to delete on Backspace.
     ime.textContent="\u200b";
     getSelection().collapse(ime.firstChild,1);
   }
   let composing=false;
   function commit(e){
     if(composing || e.isComposing || document.activeElement!==ime)return;
     let text=e.data;
     if(e.inputType==="deleteContentBackward")text="\b";
     if(e.inputType==="insertParagraph" || e.inputType==="insertLineBreak")text="\n";
     // Send ordinary edits once without changing focus or the selection.
     if(e.type==="beforeinput"){
       if(!e.cancelable || !text)return;
       e.preventDefault();
     }else{
       // Composition and non-cancellable edits have already changed the host.
       text??=ime.textContent.replace(/^\u200b/,"");
       reset();
     }
     if(text)api.typeText(text);
   }
   ime.onbeforeinput=commit;
   ime.addEventListener("compositionstart",()=>{composing=true;});
   ime.addEventListener("compositionend",e=>{composing=false;commit(e);});
   ime.oninput=commit;
   ime.onblur=()=>ime.remove();
   $("tools").append(ime);
   ime.focus({preventScroll:true});
   reset();
   navigator.virtualKeyboard?.show();
 };
}
function sendEscape(){
 if(!machine || modal.open || boot)return;
 const guest=machine.frame.contentWindow;
 guest.focus();
 const drive=machine.frame.contentDocument.querySelector("#drive[open]");
 if(drive){drive.querySelector('[value="close"]').click();return;}
 machine.api.tap("Escape");
}
$("escape").onclick=$("floatingEsc").onclick=sendEscape;
$("keys").onclick=()=>{
 dialog("Function keys");
 text("Send a key directly to TempleOS. At the prompt or in the editor, use these shortcuts for the original God commands.");
 for(const [label,code,shift] of [["F7","F7",false],["Shift + F7","F7",true],["F6","F6",false],["Shift + F6","F6",true],["Esc","Escape",false],["Shift + Esc","Escape",true],["F11","F11",false]]){
   const titles={F7:"God Word","Shift + F7":"God Passage",F6:"God Song","Shift + F6":"God Doodle",Esc:"Save & exit","Shift + Esc":"Exit without saving"};
   const button=action(titles[label],"keys",()=>{
     close();
     if(code==="Escape"&&!shift)sendEscape();
     else machine.api.tap(code,shift);
   },"fnkey");
   const key=document.createElement("kbd");key.textContent=label;button.append(key);
 }
};
let escapeTimer, escapeCaptured=false;
function cancelHold(){
 clearTimeout(escapeTimer);escapeTimer=undefined;
}
function releaseEscape(e){
 if(!e.isTrusted || e.code!=="Escape" || !escapeCaptured)return;
 escapeCaptured=false;
 e.preventDefault();e.stopImmediatePropagation();
 const tap=escapeTimer!==undefined;
 cancelHold();
 if(tap && immersive())sendEscape();
}
function listenKeys(win){
 win.addEventListener("keydown",overlayKey,true);
 win.addEventListener("keyup",releaseEscape,true);
 win.addEventListener("blur",()=>{
   cancelHold();
   // Moving focus between iframe and toolbar still permits a matching
   // keyup. Leaving the page can lose it entirely.
   if(!document.hasFocus())escapeCaptured=false;
 });
}
function overlayKey(e){
 if(!machine||!e.isTrusted)return;
 // Native key repeat can continue after the toolbar returns or the
 // browser exits F11. Keep this press out of the guest through keyup.
 // On Firefox/X11 repeated downs can all report repeat=false.
 if(e.code==="Escape" && escapeCaptured){
   e.preventDefault();e.stopImmediatePropagation();return;
 }
 // Leave the browser's own F11 toggle available even with guest focus.
 if(e.code==="F11" && !e.shiftKey && !e.altKey && !e.ctrlKey && !e.metaKey){
   e.stopImmediatePropagation();return;
 }
 if(e.currentTarget===window && !modal.open && e.code==="Escape" && $("tools").contains(e.target) &&
    !immersive() && !e.ctrlKey && !e.shiftKey && !e.altKey && !e.metaKey){
   e.preventDefault();e.stopImmediatePropagation();machine.frame.contentWindow.focus();return;
 }
 if(e.currentTarget===window && !modal.open && !e.ctrlKey && !e.metaKey && !e.altKey &&
    (e.code==="F6" || e.code==="F7")){
   e.preventDefault();e.stopImmediatePropagation();
   if(!e.repeat){machine.frame.contentWindow.focus();machine.api.tap(e.code,e.shiftKey);}
   return;
 }
 if(immersive() && !modal.open && e.ctrlKey && !e.altKey && !e.metaKey &&
    (e.code==="BracketLeft"||e.key==="[")){
   e.preventDefault();e.stopImmediatePropagation();
   if(!e.repeat)sendEscape();
   return;
 }
 if(immersive() && !modal.open && e.code==="Escape" &&
    !e.shiftKey && !e.ctrlKey && !e.altKey && !e.metaKey){
   // Deliver one tap on release. A long press exits fullscreen without
   // first closing the running program. The UA can also end the lock.
   e.preventDefault();e.stopImmediatePropagation();
   escapeCaptured=true;
   if(!e.repeat && escapeTimer===undefined){
     escapeTimer=setTimeout(()=>{
       cancelHold();
       if(nativeFull())document.exitFullscreen().catch(()=>toolbar(false));
       else fillTab(false,false);
     },1200);
   }
   return;
 }
 if(e.code==="KeyO"&&e.shiftKey&&e.altKey&&!modal.open){
   e.preventDefault();e.stopImmediatePropagation();
   if(e.repeat)return;
   if($("tools").hidden){
     fillTab(false,false);$("home").focus({preventScroll:true});
   }else hideTools();
 }
}
listenKeys(window);
function unlockEscape(){
 cancelHold();
 ++lockAttempt;
 navigator.keyboard?.unlock?.();
 $("toast").hidden=true;
 delete $("session").dataset.escape;
 displayButtons();
}
async function lockEscape(){
 const attempt=++lockAttempt;
 let locked=false;
 if(navigator.keyboard?.lock){
   try{await navigator.keyboard.lock(["Escape","F6","F7"]);locked=true;}catch{}
 }
 if(attempt!==lockAttempt || !nativeFull() || !machine)return;
 $("session").dataset.escape=locked?"locked":"fallback";
 displayButtons();
 toast(locked?"Tap Esc in TempleOS · Hold Esc to exit full screen":
       "Use the Esc button or Ctrl + [ in TempleOS. For physical Esc, leave full screen and press F11.",6000);
 if(!modal.open)machine.frame.contentWindow.focus();
}
document.addEventListener("fullscreenchange",()=>{
 if(!machine)return;
 windowFull=false;
 if(nativeFull()){
   fillTab(false,false);toolbar(true);
   void lockEscape();
 }else{
   unlockEscape();fillTab(false,false);
   setTimeout(syncWindow,300);
 }
});
$("expand").onclick=async event=>{
 if(!machine)return;
 // The optional add-on handles a trusted click in the capture phase.
 if(event.defaultPrevented){
   clearTimeout(windowPending);
   const previous=windowFull;
   windowPending=setTimeout(()=>{
     syncWindow();
     if(machine&&previous===windowFull){if(!windowFull)expandTab();else toast("Press F11 to leave full screen.");}
   },1800);
   return;
 }
 if(windowFull){
   toast("Press F11 again to leave browser full screen.");
   machine.frame.contentWindow.focus();return;
 }
 if(nativeFull()){await document.exitFullscreen().catch(()=>toolbar(false));return;}
 expandTab();
};
$("screen").onclick=display;
$("screen").setAttribute("aria-label","Display settings");
$("guide").onclick=guide;
$("options").onchange=e=>{
 if(e.target.name==="mode")setMode(mode.value);
 if(e.target.name==="source")sourceChange();
};
// Session names are browser metadata. A rename never writes the disk itself.
const sessionList=$("sessionList"), sessionName=$("sessionName");
let catalog=[], activeSession=null, recentSession=null, lookup=0, fileReady=Promise.resolve();
const localRow=row=>row?.id?.startsWith("local:");
const browserId=()=>activeSession&&!localRow(activeSession)?activeSession.id:"T";
const uniqueId=()=>"session:"+crypto.randomUUID();
const getSave=(id=browserId())=>localCopy("get",undefined,undefined,id);
const localEntry=row=>({handle:row.handle,filename:row.filename,path:row.path,alias:row});
function uniqueName(base){
 if(!base || !catalog.some(r=>r.name===base))return base;
 for(let i=2;;i++){
   const suffix=" ("+i+")";
   const label=Array.from(base).slice(0,48-suffix.length).join("")+suffix;
   if(!catalog.some(r=>r.name===label))return label;
 }
}
function refreshChoices(){
 const next=[new Option("New session","")];
 for(const local of [false,true]){
   const group=document.createElement("optgroup");
   group.label=local?"Local disks":"In this browser";
   const rows=catalog.filter(r=>!!localRow(r)===local);
   const label=r=>r.name||(local?r.filename:"Untitled session");
   const reserved=new Set(rows.map(label)), captions=new Map(), used=new Set();
   for(const row of [...rows].sort((a,b)=>a.id.localeCompare(b.id))){
     const base=label(row);
     let name=base,n=2;
     if(used.has(name)){
       do{name=base+" ("+(n++)+")";}while(reserved.has(name)||used.has(name));
     }
     used.add(name);captions.set(row.id,name);
   }
   for(const row of rows)group.append(new Option(captions.get(row.id),row.id));
   if(group.children.length)next.push(group);
 }
 sessionList.replaceChildren(...next);
 sessionList.hidden=next.length===1;
 $("library").querySelector(".caption").textContent=sessionList.hidden?"New session":"Sessions";
 sessionList.value=activeSession?.pending?"":activeSession?.id||"";
}
function upsert(row){
 catalog=[row,...catalog.filter(r=>r.id!==row.id)];
 if(recentSession?.id===row.id)recentButton(recent,row);
}
function setCurrent(row,draft=""){
 activeSession=row||null;
 sessionName.value=row?.name||draft;
 sessionName.placeholder=row?"Name this session":"Optional session name";
 $("renameSession").hidden=!row;
 $("renameSession").textContent=row?.name?"Rename":"Save name";
 $("backupSession").hidden=$("backupSession").disabled=!row;
 refreshChoices();
}
function chooseSession(row){
 ++lookup;
 source.value=localRow(row)?"file":row?"browser":"live";
 setCurrent(row);
 if(localRow(row)){
   const current=selected.find(e=>e.alias?.id===row.id);
   if(current)$("files").selectedIndex=selected.indexOf(current);
   else {
     selected=[];
     $("files").replaceChildren();$("files").hidden=true;
   }
   if(current?.file)fileDetails(current);
   else note($("fileHint"),row.handle?"Launch to open this local disk.":"Choose the matching .tvol file to reopen this session.");
 }
 showSource();
}
async function reloadCatalog(){
 const [saved,base,files]=await Promise.all([
   localCopy("list",undefined,undefined,"meta:"),
   localCopy("getKey",undefined,undefined,"T"),listLocals()
 ]);
 const browser=saved.filter(v=>v?.id?.startsWith("session:")).sort((a,b)=>b.time-a.time);
 if(base)browser.unshift(saved.find(v=>v.id==="T")||{id:"T",name:"",time:null});
 catalog=[...browser,...files];
 refreshChoices();
}
async function initializeLibrary(){
 try{
   const handle=await localCopy("get",undefined,undefined,"last-local");
   if(handle?.kind==="file"&&!recent){
     const row=await identifyLocal({handle});
     if(!recent)recentButton(handle,row);
   }
   await reloadCatalog();
   if(!machine&&!activeSession&&!sessionName.value){
     if(source.value==="browser")chooseSession(catalog.find(r=>!localRow(r)));
     if(source.value==="file"&&!selected.length&&recentSession)chooseSession(recentSession);
   }
 }catch{
   note($("message"),"Browser storage is unavailable. Local disks and downloads can still be used.",true);
 }
}
function sourceChange(){
 ++lookup;
 if(source.value==="live")setCurrent(null,activeSession?"":sessionName.value);
 else if(source.value==="browser")setCurrent(catalog.find(r=>!localRow(r)),activeSession?"":sessionName.value);
 else if(selected.length)selectedFile();
 else if(recentSession)return chooseSession(recentSession);
 else setCurrent(null,activeSession?"":sessionName.value);
 showSource();
}
function fileDetails(entry){
 const file=entry.file;
 note($("fileHint"),size(file.size)+" · "+new Date(file.lastModified).toLocaleString()+
     (entry.handle?" · Sync to this file":" · Download to save"));
}
function relabelFiles(){
 for(const [i,entry] of selected.entries()){
   const label=entry.alias?.name||entry.path||entry.file.name;
   if($("files").options[i])$("files").options[i].text=label;
 }
 $("files").hidden=!selected.length||(selected.length===1 && !!selected[0].alias?.name);
}
function selectedFile(){
 const token=++lookup, entry=selected[$("files").selectedIndex];
 const draft=!activeSession?sessionName.value:"";
 setCurrent(null,draft);
 if(!entry){note($("fileHint"),"No .tvol disks found. Select a disk exported by this port.",true);return;}
 fileDetails(entry);
 fileReady=(async()=>{
   // Merely browsing a folder must not store a file handle.
   const row=entry.alias||await identifyLocal(entry,false)||
     {id:"local:"+crypto.randomUUID(),pending:true,filename:entry.file.name,name:""};
   if(token!==lookup)return;
   entry.alias=row;if(!row.pending)upsert(row);
   setCurrent(row);
   if(!row.name)sessionName.value=draft;
   relabelFiles();
 })().catch(()=>{if(token===lookup)note($("fileHint"),"Name storage is unavailable. You can still open this disk.",true);});
}
async function renameSelected(){
 await fileReady;
 const current=activeSession;
 const name=cleanName(sessionName.value);
 if(!current||name===current.name)return name;
 let row;
 if(localRow(current)){
   const base=current.pending?await identifyLocal(selected.find(e=>e.alias===current)):current;
   row=await saveLocalName(base,name);
   for(const entry of selected)if(entry.alias===current||entry.alias?.id===row.id)entry.alias=row;
   relabelFiles();
 }else row=await localCopy("rename",name,current.time,current.id);
 upsert(row);setCurrent(row);
 return name;
}
sessionList.onchange=()=>chooseSession(catalog.find(r=>r.id===sessionList.value));
$("renameSession").onclick=()=>{
 if(activeSession && sessionName.value===activeSession.name){
   sessionName.focus();sessionName.select();return;
 }
 run(async()=>{
   const name=await renameSelected();
   message(name?"Session saved as "+name+".":"Session name cleared.");
 });
};
sessionName.onkeydown=e=>{
 if(e.key==="Enter"){e.preventDefault();if(activeSession)$("renameSession").click();}
};
$("backupSession").onclick=()=>run(async()=>{
 const name=await renameSelected(),row=activeSession;
 let bytes;
 if(localRow(row)){
   const entry=selected.find(e=>e.alias?.id===row.id)||localEntry(row);
   if(!entry.file&&!entry.handle)throw new Error("Select the matching local disk before backing it up.");
   bytes=(await openDisk(entry)).bytes;
   const tmp=await createGuest(null,"nn",true);
   try{await tmp.api.validateDisk(bytes);}finally{release(tmp.frame);}
 }else bytes=(await getSave(row.id))?.bytes;
 if(!bytes)throw new Error("This disk is unavailable. Refresh the session list.");
 download(await packSession(name,bytes),backupName(name));
 message("Backup download requested. It includes the session name and saved T: drive.");
});
$("restoreSession").onclick=()=>{$("sessionImport").value="";$("sessionImport").click();};
$("sessionImport").onchange=()=>run(async()=>{
 const file=$("sessionImport").files[0];
 if(!file)return;
 message("Checking the session backup…");
 const {bytes,name}=await unpackSession(file);
 const tmp=await createGuest(null,"nn",true);
 try{await tmp.api.validateDisk(bytes);}finally{release(tmp.frame);}
 await reloadCatalog();
 const id=uniqueId(),title=uniqueName(name);
 await commitBrowser({time:null},bytes.slice(),id,title);
 await reloadCatalog();
 chooseSession(catalog.find(r=>r.id===id));
 message("Restored "+(title||"an unnamed session")+" as a separate browser disk. Launch only if you trust its startup files.");
});

let recent;
function recentButton(handle,row=null){
 recent=handle;recentSession=row;
 $("recent").hidden=!handle;
 $("recent").textContent=handle?"Reopen "+(row?.name||handle.name):"";
}
function rememberHandle(handle,row=null){
 if(!handle)return;
 recentButton(handle,row);
 // Storing only the handle is optional. Never require browser storage
 // for a local write, and never reopen a file without an explicit click.
 localCopy("put",handle,undefined,"last-local").catch(()=>{});
}
function pickFiles(list,selectedHandle){
 selected=list.filter(e=>/\.tvol$/i.test(e.file.name)).sort((a,b)=>b.file.lastModified-a.file.lastModified);
 const files=$("files");
 files.replaceChildren(...selected.map(e=>new Option(e.path||e.file.name)));
 if(selectedHandle)files.selectedIndex=selected.findIndex(e=>e.handle===selectedHandle);
 files.hidden=selected.length===0;
 $("launchText").textContent=selected.length?"Launch TempleOS":"Choose disk file";
 selectedFile();
}
async function pickFolderEntries(list){
 // Resolve all saved names before showing a folder, including unselected disks.
 // Avoid reading unrelated file contents on browsers without file handles.
 const known=await listLocals().catch(()=>[]);
 for(const entry of list){
   if(!/\.tvol$/i.test(entry.file.name))continue;
   if(known.some(row=>row.name && (entry.handle?row.handle:!row.handle&&row.path===entry.path)))
     entry.alias=await identifyLocal(entry,false).catch(()=>null);
 }
 pickFiles(list);
}
function size(n){return n<1048576?Math.ceil(n/1024)+" KiB":(n/1048576).toFixed(1)+" MiB";}
async function selectHandle(handle){
 if(handle.requestPermission && await handle.requestPermission({mode:"read"})!=="granted")
   throw new Error("Choose the disk again to grant read access.");
 pickFiles([{file:await handle.getFile(),handle,path:handle.name}]);
 await fileReady;
}
async function chooseDisk(folder=false){
 note($("message"),"");
 if(folder && canWrite){
   const root=await window.showDirectoryPicker({mode:"read"});
   note($("fileHint"),"Looking for .tvol files…");
   await pickFolderEntries(await diskFiles(root));
 }else if(!folder && window.showOpenFilePicker){
   const [handle]=await window.showOpenFilePicker({types:diskTypes,multiple:false,excludeAcceptAllOption:true});
   await selectHandle(handle);
 }else{
   const input=$(folder?"directory":"oneFile");
   input.value="";input.click();
 }
}
$("recent").onclick=()=>run(()=>selectHandle(recent));
$("pick").onclick=()=>run(()=>chooseDisk());
$("folder").onclick=()=>run(()=>chooseDisk(true));
for(const id of ["oneFile","directory"]){
 $(id).onchange=()=>{
   note($("message"),"");
   const entries=Array.from($(id).files,file=>({file,path:file.webkitRelativePath||file.name}));
   if(entries.length>1)run(()=>pickFolderEntries(entries));else pickFiles(entries);
 };
}
$("files").onchange=selectedFile;
function release(frame){
 frame.templeHost=null;frame.remove();
}
function resetStage(){
 $("wait").hidden=true;$("session").hidden=true;$("landing").hidden=false;
 $("tools").hidden=false;$("peek").hidden=$("reveal").hidden=true;
 document.title="TempleOS · Launch";scene();showSource();
}
function makeSync(destination,target,name="",key=null,local=null){
 return {destination,[destination]:target,auto:false,error:"",name,
   key:key||(name?uniqueId():"T"),record:local};
}
async function rememberLocalSync(sync,entry){
 try{
   let row=sync.record;
   if(row && ((!row.handle&&!entry.handle) ||
      (entry.handle&&row.handle&&await entry.handle.isSameEntry(row.handle)))){
     row=await refreshLocal(row,entry);
   }else{
     row=await identifyLocal(entry);
     if(!row.name&&sync.name)row=await saveLocalName(row,sync.record?uniqueName(sync.name):sync.name);
   }
   sync.record=row;entry.alias=row;upsert(row);
   if(row.name)sync.name=row.name;
   return row;
 }catch(error){
   if(sync.name)throw new Error("The local disk was saved, but its session name could not be saved. "+error.message);
   return null;
 }
}
function targetLabel(sync){
 return sync.name || (sync.destination==="local"?sync.local?.file?.name:"Browser disk");
}
function useSavedBrowser(sync){
 const row=catalog.find(r=>r.id===sync.key)||{id:sync.key,name:sync.name,time:null};
 upsert(row);setCurrent(row);
}

function updateStatus(){
 const {sync,title}=machine;
 const at=sync[sync.destination]?.synced;
 const time=at?new Date(at).toLocaleTimeString():"";
 const detail=sync.error?"Sync paused":(sync.auto?"Auto-sync on":"")+(time?(sync.auto?" · ":"")+"Synced "+time:"");
 const label=sync.name||title;document.title="TempleOS · "+label;
 $("name").textContent=label+(detail?" · "+detail:"");
 $("home").classList.toggle("problem",!!sync.error);
 $("home").title=sync.error||detail||"Sync or end session";
}
function stopAuto(){
 clearTimeout(machine.timer);
 machine.sync.auto=false;
}
function schedule(){
 const current=machine;
 clearTimeout(current.timer);
 if(!current.sync.auto)return;
 const tick=async()=>{
   if(machine!==current||!current.sync.auto)return;
   if(document.hidden||job||modal.open||!machine.api.canSync()){
     current.timer=setTimeout(tick,15000);
     return;
   }
   await run(async()=>{
     try{await syncDisk("auto");}
     catch(e){
       if(machine!==current)return;
       stopAuto();current.sync.error=e.message||"Could not sync T:.";
       updateStatus();toast("Auto-sync paused. Open Session to check the disk.",8000);
     }
   });
 };
 current.timer=setTimeout(tick,300000);
}
function finishSession(){
 stopAuto();
 if(filled())fillTab(false);
 modal.close();
 unlockEscape();
 if(document.fullscreenElement)document.exitFullscreen().catch(()=>{});
 escapeCaptured=false;release(machine.frame);machine=null;refreshChoices();resetStage();$("launch").focus();
}
function confirmDispose(){
 dialog("Dispose session?");
 text("Discard changes since the last save and close all running programs? Saved disks will stay intact. Any open documents and mounted drives will be lost.");
 action("Keep session","back",sessionPanel,"primary");
 action("Discard changes","trash",finishSession,"danger");
}
function sessionPanel(){
 const sync=machine.sync, local=sync.destination==="local",target=sync[sync.destination];
 const direct=!local||target?.handle||canSaveFile||canWrite;
 dialog("Save or end session");
 const box=document.createElement("div");
 box.className="destination";
 box.innerHTML='<div class="row"><label for="syncTarget">Sync T: to</label><select id="syncTarget"><option value="browser">Browser disk</option><option value="local">Local disk</option></select></div><div class="row"><span class="path"></span></div><small></small>';
 content.append(box);
 const select=$("syncTarget");
 select.value=sync.destination;
 select.onchange=()=>{
   stopAuto();sync.destination=select.value;sync.error="";
   updateStatus();sessionPanel();$("syncTarget").focus();
 };
 const path=box.querySelector(".path");
 path.textContent=local?(target&&sync.name)||target?.path||target?.file.name||(direct?"Choose a .tvol on first sync":"Download a .tvol"):
   sync.name||"This browser · "+location.host;
 const hint=box.querySelector("small");
 hint.textContent=target?.synced?"Last synced "+new Date(target.synced).toLocaleString():
   local?(target?.handle?"Updates this disk in place.":direct?"Choose where to save your disk.":"Select the downloaded file to verify each sync."):
   target?"Updates your saved browser disk.":sync.name?"Creates a separate browser session.":"You’ll be asked before replacing a saved disk.";
 if(local && target?.handle && canSaveFile){
   const change=action("Save as…","open",()=>syncDisk("now",true),"text");
   path.parentNode.append(change);
 }
 if(direct){
   const toggle=document.createElement("label");
   toggle.className="autosync";
   toggle.innerHTML='<input type="checkbox" id="autoSync"><span>Auto-sync every 5 minutes</span>';
   box.append(toggle);
   $("autoSync").checked=sync.auto;
   $("autoSync").onchange=e=>{
     if(!e.target.checked){stopAuto();updateStatus();return;}
     e.target.checked=false;
     run(()=>syncDisk("enable"));
   };
 }
 text("Save your documents in TempleOS first. Sync saves T: only. Export A: and F: separately.");
 function sessionAction(label,hint,symbol,handler,style=""){
   const button=action(label,symbol,handler,"sessionAction "+style);
   button.setAttribute("aria-label",label);
   button.setAttribute("aria-description",hint);
 }
 sessionAction("Sync now","Save and keep working.","sync",()=>syncDisk("now"),"primary");
 sessionAction("Sync & end session","Save and return to the launcher.","exit",()=>syncDisk("end"));
 sessionAction("Sync to new session","Save and restart TempleOS from this disk.","restart",()=>syncDisk("restart"));
 sessionAction("Dispose session","Leave without saving recent changes.","trash",confirmDispose,"danger");
 if(sync.error)message(sync.error,true);
}
$("home").onclick=sessionPanel;
function selectSaved(local,sync){
 if(!local){
   source.value="browser";useSavedBrowser(sync);
   return;
 }
 source.value="file";
 const rest=local.handle?selected.filter(e=>e.handle!==local.handle):[];
 pickFiles([local,...rest],local.handle);
 rememberHandle(local.handle,local.alias);
}
// Never assume clicking an anchor saved data. Without write handles the user
// must select the downloaded disk before ending or replacing a running guest.
async function verifyDownload(bytes,name,what){
 download(bytes,name);
 dialog("Verify local disk");
 text("Save "+name+" in your disk folder. Select the saved file to verify it before continuing. Your current session will stay open until the disk matches.");
 const input=document.createElement("input");
 input.type="file";input.id="verifyFile";input.accept=".tvol";input.hidden=true;
 content.append(input);
 action("Select saved disk","open",()=>{input.value="";input.click();},"primary");
 action("Download again","download",()=>download(bytes,name));
 action("Back to session","back",sessionPanel);
 input.onchange=()=>{
   const file=input.files[0];
   if(file)run(async()=>{
     const hash=await fingerprint(bytes);
     if(hash!==await fingerprint(await readBytes(file)))
       throw new Error("That disk doesn’t match. Select the new download or go back to your session.");
     await afterSync(what,bytes,{file,path:file.webkitRelativePath||file.name,hash,synced:Date.now()});
   });
 };
}
async function syncDisk(what,saveAs=false){
 const sync=machine.sync,local=sync.destination==="local",manual=what!=="auto";
 const prior=sync[sync.destination];
 try{
   const target=local?await prepareLocal(prior,manual,saveAs):await chooseBrowser(prior,manual,sync.key);
   if(sync!==machine.sync)return;
   if(manual)message("Syncing T:…");
   const bytes=await getDisk(false);
   if(!bytes?.length)throw new Error("Could not prepare T:.");
   if(sync!==machine.sync)return;
   if(!target)return verifyDownload(bytes,prior?.file.name||diskName(),what);
   const result=local?await commitLocal(target,bytes):await commitBrowser(target,bytes,sync.key,sync.name);
   if(sync===machine.sync)await afterSync(what,bytes,result);
 }catch(e){
   if(manual && e.name!=="AbortError" && sync.auto){
     stopAuto();updateStatus();
     if($("autoSync"))$("autoSync").checked=false;
   }
   if(e.name==="NotFoundError")throw new Error("The disk was moved or deleted. Save as a new file or switch to Browser disk.");
   if(e.name==="NotAllowedError")throw new Error("File access was denied. Allow access, use Save as or switch to Browser disk.");
   throw e;
 }
}
async function afterSync(what,bytes,result){
 const current=machine,sync=current.sync;
 sync[sync.destination]=result;sync.error="";
 const local=sync.destination==="local"?result:null;
 if(local)await rememberLocalSync(sync,local);
 else {
   const meta=await getSave("meta:"+sync.key).catch(()=>null);
   if(meta){sync.name=meta.name;upsert(meta);}
 }
 if(what==="enable")sync.auto=true;
 updateStatus();
 if(what==="auto"){schedule();return;}
 selectSaved(local,sync);
 try{localStorage.setItem("TempleOS.launch.sync",sync.destination);}catch{}
 const title=targetLabel(sync);
 const msg="Synced to "+title+" · "+size(bytes.length);
 if(what==="end"){finishSession();note($("message"),msg);return;}
 schedule();
 if(what==="restart"){
   message("Synced. Starting a new session…");
   let next;
   try{next=await createGuest(bytes,$("entry").value,false,true);}
   catch(e){throw new Error("Disk saved. Your session is still open. New session failed. "+e.message);}
   clearTimeout(current.timer);
   modal.close();release(current.frame);
   activate(next,title,sync);schedule();
   toast("New session · "+msg);
   return;
 }
 sessionPanel();message(what==="enable"?"Auto-sync on · "+msg:msg);
}
// The child owns all guest input and timers. Returning to the launcher disposes
// the entire context. No guest is started until Launch or Install is requested.
function createGuest(disk,answers,temporary,replacing=false){
 if(boot||(machine&&!replacing))throw new Error("A session is already running.");
 const frame=document.createElement("iframe");
 frame.title="TempleOS desktop";
 if(replacing)frame.style.visibility="hidden";
 if(!temporary && !replacing){
   $("landing").hidden=true;$("session").hidden=false;$("wait").hidden=false;
   $("wait").querySelector("strong").textContent=disk?"Booting RedSea disk…":"Starting TempleOS…";
 }
 const task={frame};boot=task;
 return new Promise((resolve,reject)=>{
   function finish(api,error){
     if(boot!==task)return;
     clearTimeout(timer);boot=null;frame.templeHost=null;
     if(error){
       release(frame);if(!temporary && !replacing)resetStage();else layout();reject(error);return;
     }
     resolve({frame,api});
   }
   const timer=setTimeout(()=>finish(null,new Error("Startup timed out. Check the server and try again.")),60000);
   task.stop=()=>finish(null,new DOMException("Canceled","AbortError"));
   frame.templeHost={disk,answers,ready:api=>finish(api),failed:e=>finish(null,e),
     busy:()=>machine?.frame===frame && job,
     browserTarget:()=>machine?.frame===frame?{key:machine.sync.key,name:machine.sync.name}:null,
     browserChanged(time){
       if(machine?.frame!==frame)return;
       machine.sync.browser=time?{time,synced:time}:null;
       const {key,name}=machine.sync;
       if(time){
         if(!catalog.some(row=>row.id===key))upsert({id:key,name,time});
       }else{
         if(machine.sync.destination==="browser")stopAuto();
         catalog=catalog.filter(row=>row.id!==key);
         if(activeSession?.id===key)setCurrent(null);
       }
       updateStatus();
     },
     restored(saved){
       if(machine?.frame!==frame)return;
       stopAuto();
       machine.sync=saved?makeSync("browser",{time:saved.time},saved.name,saved.key):
         makeSync("browser",null,"",uniqueId());
       machine.title="Restored disk";updateStatus();
     }
   };
   frame.onerror=()=>finish(null,new Error("Desktop could not load."));
   const url=new URL("desktop.html",location.href);
   if(new URLSearchParams(location.search).has("debug"))url.search="?debug";
   frame.src=url.href;
   $("viewport").append(frame);
   layout();
 });
}
$("stop").onclick=()=>boot?.stop();
function activate(result,title,sync){
 machine={...result,title,sync};
 $("wait").hidden=true;
 document.title="TempleOS · "+title;
 if(navigator.maxTouchPoints && result.api.typeText && !$("keyboard"))addKeyboardButton();
 listenKeys(result.frame.contentWindow);
 result.frame.style.visibility="";
 layout();result.frame.contentWindow.focus();
 syncWindow();if(windowFull&&!filled())fillTab(true,false);
 displayButtons();updateStatus();
}
async function launch(disk,title,sync=makeSync(radioValue("sync")==="local"?"local":"browser")){
 if(modal.open)close();
 const result=await createGuest(disk,$("entry").value,false);
 activate(result,title,sync);
 if(sync.local?.handle)rememberHandle(sync.local.handle,sync.record);
 if(document.fullscreenElement)void lockEscape();
}
$("options").onsubmit=e=>{
 e.preventDefault();
 run(async()=>{
   note($("message"),"");
   if(source.value==="live"){
     const name=cleanName(sessionName.value);
     return launch(null,"Live CD",makeSync(name?"browser":radioValue("sync")==="local"?"local":"browser",null,name));
   }
   if(source.value==="browser"){
     const name=await renameSelected(),id=browserId();
     const save=await getSave(id);
     if(!save)return installDialog();
     if(!(save.bytes instanceof Uint8Array))throw new Error("The saved drive is unreadable. Choose a backup or install a new disk.");
     return launch(save.bytes,"Browser disk",makeSync("browser",{time:save.time},name,id));
   }
   const entry=selected[$("files").selectedIndex]||(activeSession?.handle&&localEntry(activeSession));
   if(!entry)return chooseDisk();
   const name=await renameSelected();
   const {bytes,local}=await openDisk(entry);
   const record=activeSession;
   const sync=makeSync("local",local,name,null,record?.pending?null:record);
   await launch(bytes,local.file.name,sync);
   if(record?.pending){
     const row=await identifyLocal(local).catch(()=>null);
     if(row){
       entry.alias=sync.record=row;upsert(row);setCurrent(row);
       if(local.handle)recentButton(local.handle,row);
     }
   }
 });
};
function download(bytes,name=diskName()){
 const a=document.createElement("a");
 a.download=name;
 a.href=URL.createObjectURL(new Blob([bytes],{type:"application/octet-stream"}));
 a.click();setTimeout(()=>URL.revokeObjectURL(a.href),30000);
}
async function getDisk(install){
 if(machine)return install?machine.api.install():machine.api.snapshot();
 const tmp=await createGuest(null,"nn",true);
 try{return await tmp.api.install();}
 finally{release(tmp.frame);}
}
async function write(destination,install){
 let folder,previous,target;
 const name=machine?machine.sync.name:cleanName(sessionName.value);
 const key=machine?machine.sync.key:(source.value==="browser"?browserId():name?uniqueId():"T");
 if(destination==="browser"){
   previous=await getSave(key);
   if(previous&&!confirm("Replace the browser disk saved "+new Date(previous.time).toLocaleString()+"? Download it first if you need a copy."))return;
 }
 if(destination==="folder")folder=await window.showDirectoryPicker({mode:"readwrite"});
 message(install?"Installing files on a fresh RedSea disk…":"Checking and copying T:…");
 const bytes=await getDisk(install);
 if (!bytes.length) throw new Error("Could not prepare the drive.");
 const label=size(bytes.byteLength);
 let report;
 if(destination==="browser"){
   target=await commitBrowser({time:previous?.time??null},bytes,key,name);
   const row=await getSave("meta:"+key)||{id:key,name,time:null};
   upsert(row);
   if(!machine)setCurrent(row);
   if(machine){
     machine.sync.browser=install?null:target;
     if(install && machine.sync.destination==="browser")stopAuto();
     updateStatus();
   }
   showSource();
   report="Saved in this browser · "+label;
 }else if(folder){
   target=await commitLocal(await newInFolder(folder),bytes);
   const file=name||target.file.name;
   const row=await rememberLocalSync({name},target);
   rememberHandle(target.handle,row);
   report="Saved "+file+(folder.name?" in "+folder.name:"")+" · "+label;
 }else{
   download(bytes);report="Disk download requested · "+label;
 }
 if(!machine){
   $("entry").value="nn";
   dialog("Disk installed");
   text(report);
   text("Boot this virtual disk now, or open it later with "+(destination==="browser"?"Browser disk on this address.":"Local disk and its .tvol file."));
   if(destination==="browser"){source.value="browser";showSource();}
   if(folder){source.value="file";pickFiles([target]);showSource();}
   const sync=makeSync(destination==="browser"?"browser":"local",target,name,destination==="browser"?key:null,target?.alias);
   action("Boot installed disk","play",()=>launch(bytes,destination==="browser"?"Browser disk":target?.file.name||"Installed disk",sync),"primary");
   action("Back to launcher","back",close);
 }else message(report);
}
function installDialog(){
 dialog("Install to disk");
 text("Create a new 64 MiB RedSea disk from "+(machine?"the current T: drive. Save open files inside TempleOS first.":"the supplied Live CD.")+" This installs the web port’s files and Home defaults. It won’t partition your computer.");
 action("Install in this browser","save",()=>write("browser",true),"primary");
 if(canWrite)action("Install to a folder","open",()=>write("folder",true));
 action("Download installed disk","download",()=>write("download",true));
 text("Browser storage belongs to this address and profile. Keep a .tvol download as a backup."+(canWrite?"":" To save in a folder, move the download there."));
}
function diskPanel(){
 dialog("Disk controls");
 text("Save open files inside TempleOS first. Use Session to sync T: in place or turn on automatic sync. These controls make separate copies.");
 action("Save in browser","save",()=>write("browser",false),"primary");
 action("Download disk (.tvol)","download",()=>write("download",false));
 if(canWrite)action("Save a new copy to a folder","open",()=>write("folder",false));
 action("Install to disk","install",installDialog);
 action("More drives · Shift+F2","menu",()=>{
   close();machine.api.controls();
 });
 text("Use More drives for restoring backups, ISO, FAT32 and offline startup. T: saves exclude A: and F:.");
}
async function manage(){
 const key=browserId(),value=await getSave(key);
 if(!value)return installDialog();
 const prior=await getSave(key+"-previous");
 dialog("Browser disk");
 text((activeSession?.name?activeSession.name+" · ":"")+stamp(value)+" · "+size(value.bytes.length));
 action("Download saved disk","download",()=>download(value.bytes));
 if(prior)action("Download previous disk · "+stamp(prior),"download",()=>download(prior.bytes));
 action("Install a fresh disk","install",installDialog);
 action("Delete browser disk","trash",async()=>{
   if(!confirm("Delete the disk saved "+new Date(value.time).toLocaleString()+" and its recovery copy from this browser?"))return;
   await localCopy("delete",undefined,value.time,key);close();await reloadCatalog();chooseSession(catalog.find(r=>!localRow(r)));
 },"danger");
}
$("disks").onclick=diskPanel;
$("install").onclick=installDialog;
$("manage").onclick=()=>run(manage);
$("loading").hidden=true;$("launch").disabled=false;showSource();
void initializeLibrary();
