(function () {
  "use strict";
  const selected = [];
  let receiving = false, paused = false;
  const samples = [];
  const $ = (id) => document.getElementById(id);
  function fmtB(b) { const u=["B","KiB","MiB","GiB"]; let v=Number(b)||0,i=0; while (v>=1024&&i<3) { v/=1024; i++; } return v.toFixed(2)+" "+u[i]; }
  function rFiles() {
    const ul=$("file-list"); ul.textContent="";
    selected.forEach((p,idx)=>{ const li=document.createElement("li"),s=document.createElement("span"),b=document.createElement("button"); s.textContent=p; b.className="btn small"; b.textContent="Remove"; b.onclick=()=>{ selected.splice(idx,1); rFiles(); }; li.appendChild(s); li.appendChild(b); ul.appendChild(li); });
  }
  function rPeers(ps) {
    const ul=$("peer-list"); ul.textContent=""; $("peer-empty").classList.toggle("hidden",ps.length>0);
    ps.forEach((p)=>{ const li=document.createElement("li"),s=document.createElement("span"),b=document.createElement("button"); s.textContent=p.name+" ("+p.ip+":"+p.port+")"; b.className="btn small"; b.textContent="Select"; b.onclick=()=>{ $("manual-target").value=p.ip+":"+p.port; }; li.appendChild(s); li.appendChild(b); ul.appendChild(li); });
  }
  function drawC() {
    const cv=$("tr-chart"),ctx=cv.getContext("2d"); ctx.clearRect(0,0,cv.width,cv.height); if (samples.length<2) { return; }
    const mx=Math.max(1,...samples); ctx.strokeStyle="#2563eb"; ctx.lineWidth=2; ctx.beginPath();
    samples.forEach((v,i)=>{ const x=(i/(samples.length-1))*cv.width,y=cv.height-(v/mx)*(cv.height-8)-4; i?ctx.lineTo(x,y):ctx.moveTo(x,y); }); ctx.stroke();
  }
  document.querySelectorAll(".nav-btn").forEach((b)=>{ b.onclick=()=>{ document.querySelectorAll(".nav-btn").forEach((x)=>x.classList.remove("active")); document.querySelectorAll(".view").forEach((x)=>x.classList.remove("active")); b.classList.add("active"); $("view-"+b.dataset.view).classList.add("active"); }; });
  const dz=$("drop-zone"); dz.addEventListener("dragover",(e)=>{ e.preventDefault(); dz.classList.add("over"); }); dz.addEventListener("dragleave",()=>dz.classList.remove("over")); dz.addEventListener("drop",(e)=>{ e.preventDefault(); dz.classList.remove("over"); });
  $("btn-pick-files").onclick=async()=>{ const r=await window.xfer_pick_paths({kind:"files"}); if (r&&r.ok) { r.data.forEach((p)=>selected.push(p)); rFiles(); } };
  $("btn-pick-folders").onclick=async()=>{ const r=await window.xfer_pick_paths({kind:"folders"}); if (r&&r.ok) { r.data.forEach((p)=>selected.push(p)); rFiles(); } };
  $("btn-pick-dest").onclick=async()=>{ const r=await window.xfer_pick_paths({kind:"dest"}); if (r&&r.ok&&r.data.length) { $("cfg-dest").value=r.data[0]; } };
  $("btn-refresh").onclick=async()=>{ const r=await window.xfer_discover_poll(); if (r&&r.ok) { rPeers(r.data); } };
  $("btn-toggle-recv").onclick=async()=>{
    if (!receiving) { const r=await window.xfer_start_recv({}); if (r&&r.ok) { receiving=true; $("recv-status").textContent="Listening"; $("recv-addr").textContent=r.data.ip+":"+r.data.port; $("recv-uri").value=r.data.uri; $("qr-img").src="data:image/svg+xml;charset=utf-8,"+encodeURIComponent(r.data.svg); $("qr-wrap").classList.remove("hidden"); $("btn-toggle-recv").textContent="Stop Receiving"; } }
    else { await window.xfer_stop_recv(); receiving=false; $("recv-status").textContent="Standby"; $("recv-addr").textContent="Not listening"; $("qr-wrap").classList.add("hidden"); $("btn-toggle-recv").textContent="Start Receiving"; }
  };
  $("btn-copy-uri").onclick=()=>window.xfer_copy_text({text:$("recv-uri").value});
  $("btn-save-cfg").onclick=async()=>{ const p={device_name:$("cfg-name").value,dest_dir:$("cfg-dest").value,theme:$("cfg-theme").value,crypto_mode:$("cfg-crypto").value,pool_mib:Number($("cfg-pool").value)}; await window.xfer_save_config(p); document.documentElement.dataset.theme=p.theme; $("local-name").textContent=p.device_name; };
  $("btn-sas-accept").onclick=()=>{ $("modal-sas").classList.add("hidden"); window.xfer_confirm_auth({accepted:true}); };
  $("btn-sas-reject").onclick=()=>{ $("modal-sas").classList.add("hidden"); window.xfer_confirm_auth({accepted:false}); };
  $("btn-pause").onclick=()=>{ paused=!paused; $("btn-pause").textContent=paused?"Resume":"Pause"; (paused?window.xfer_pause:window.xfer_resume)(); };
  $("btn-send").onclick=async()=>{ if (!selected.length||!$("manual-target").value.trim()) { return; } await window.xfer_start_send({target:$("manual-target").value.trim(),path:selected[0]}); };
  $("btn-cancel").onclick=()=>window.xfer_cancel({keep_partial:true});
  window.__xferOnEvent=(ev)=>{
    if (ev.type==="files_dropped") { ev.paths.forEach((p)=>selected.push(p)); rFiles(); }
    else if (ev.type==="state") {
      if (ev.sas) { $("sas-digits").textContent=ev.sas.slice(0,3)+" "+ev.sas.slice(3); $("modal-sas").classList.remove("hidden"); }
      if (ev.state==="TRANSFERRING") { $("modal-transfer").classList.remove("hidden"); }
      if (ev.state==="COMPLETED"||ev.state==="CANCELLED"||ev.state==="FAILED") { $("modal-sas").classList.add("hidden"); $("modal-transfer").classList.add("hidden"); }
    }
  };
  setInterval(async()=>{
    const r=await window.xfer_discover_poll(); if (r&&r.ok) { rPeers(r.data); }
    const s=await window.xfer_stats();
    if (s&&s.ok&&s.data&&s.data.state==="TRANSFERRING") {
      const d=s.data; $("bar-bytes").style.width=(d.total_bytes?d.disk_bytes_done*100/d.total_bytes:0).toFixed(1)+"%"; $("bar-files").style.width=(d.total_files?d.files_done*100/d.total_files:0).toFixed(1)+"%";
      $("tr-bytes").textContent=fmtB(d.disk_bytes_done)+" / "+fmtB(d.total_bytes); $("tr-files").textContent=d.files_done+" / "+d.total_files+" files"; $("tr-speed").textContent=fmtB(d.net_bps)+"/s"; $("tr-eta").textContent="ETA "+d.eta+"s";
      samples.push(d.net_bps); if (samples.length>60) { samples.shift(); } drawC();
    }
  },1000);
  window.addEventListener("DOMContentLoaded",async()=>{
    const r=await window.xfer_init_state();
    if (r&&r.ok) { $("local-name").textContent=r.data.device_name; $("cfg-name").value=r.data.device_name; $("cfg-dest").value=r.data.dest_dir; $("cfg-theme").value=r.data.theme; $("cfg-crypto").value=r.data.crypto_mode; $("cfg-pool").value=String(r.data.pool_mib); document.documentElement.dataset.theme=r.data.theme; if (r.data.addrs.length) { $("local-ip").textContent=r.data.addrs[0].ip; } }
  });
})();
