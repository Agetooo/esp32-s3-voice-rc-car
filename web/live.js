"use strict";
// Real telemetry from tools/web_live.py. Reuses the helpers in demo.js.
const STALE_MS = 3500;
const HISTORY_LIMIT = 200;
const commands = {
  stop: ["Dừng", "Stop", "■  ĐÃ DỪNG"],
  forward: ["Tiến", "Move forward", "↑  ĐANG TIẾN"],
  backward: ["Lùi", "Reverse", "↓  ĐANG LÙI"],
  left: ["Rẽ trái", "Turn left", "↰  ĐANG RẼ TRÁI"],
  right: ["Rẽ phải", "Turn right", "↱  ĐANG RẼ PHẢI"],
  emergency_stop: ["Dừng khẩn cấp", "Emergency stop", "■  DỪNG KHẨN CẤP"]
};
const sources = {manual: "Nút bấm", voice: "Giọng nói", system: "Hệ thống"};
let previous = null, receivedAt = 0, serverUp = false, remoteOffline = false;

function log(source, text) {
  history.unshift([new Date().toLocaleTimeString("vi-VN", {hour12: false}), source, text]);
  history.length = Math.min(history.length, HISTORY_LIMIT);
  renderLog();
}

// Each side is true (obstacle), false (clear) or null (unknown).
function setZones(front, rear) {
  for (const [side, label, blocked] of [["front", "Trước", front], ["rear", "Sau", rear]]) {
    const known = typeof blocked === "boolean";
    get(side).classList.toggle("blocked", blocked === true);
    get(side).classList.toggle("unknown", !known);
    get(side + "Label").textContent = label + (!known ? "" : blocked ? " · Có vật cản" : " · Thông thoáng");
  }
}

function obstacleText({blocked_front: front, blocked_rear: rear}) {
  if (front && rear) return "phía trước và phía sau";
  if (front) return "phía trước";
  return rear ? "phía sau" : "chưa rõ phía nào";
}

function setMode(text, live) {
  get("mode").textContent = "●  " + text;
  get("mode").classList.toggle("live", live);
}

function noData(tag, movement, notice) {
  setMode(tag, false);
  setZones(null, null);
  setButtons();
  get("movement").textContent = movement;
  showVehicleEvent(notice, true);
}

function render() {
  if (!serverUp) {
    return noData("Mất kết nối", "KHÔNG CÓ DỮ LIỆU", "Cửa sổ mo-web đã tắt. Bấm đúp mo-web.command để mở lại.");
  }
  if (!previous || Date.now() - receivedAt > STALE_MS) {
    return noData("Chờ tay cầm", "KHÔNG CÓ DỮ LIỆU", remoteOffline
      ? "Tay cầm đang tắt hoặc mất Wi-Fi."
      : "Chưa nhận được dữ liệu từ tay cầm.");
  }
  setMode("Dữ liệu thật", true);
  const [name, , moving] = commands[previous.command] || commands.stop;
  if (!previous.link) {
    setZones(null, null);
    setButtons();
    get("movement").textContent = "CHƯA KẾT NỐI VỚI XE";
    return showVehicleEvent("Tay cầm chưa nhận được tín hiệu từ xe. Hãy bật xe.", true);
  }
  // Voice and system commands are not button presses.
  setButtons(previous.source === "manual" ? previous.command : "");
  const {blocked, blocked_front: front, blocked_rear: rear} = previous;
  setZones(blocked ? front : false, blocked ? rear : false);
  if (previous.estop) get("movement").textContent = commands.emergency_stop[2];
  else if (!previous.moving) get("movement").textContent = commands.stop[2];
  else get("movement").textContent = previous.command === "stop" ? "ĐANG CHẠY" : moving;
  if (previous.estop) showVehicleEvent("Xe đang dừng khẩn cấp.", true);
  else if (blocked) showVehicleEvent(`Phát hiện vật cản ${obstacleText(previous)}.`, true);
  else showVehicleEvent(`Lệnh gần nhất: ${name} · ${sources[previous.source]} · Tốc độ đặt ${previous.speed}/255`);
}

function voiceEntry(phrase) {
  const at = new Date().toLocaleTimeString("vi-VN", {hour12: false});
  entry = element("div", "", "entry");
  entry.append(element("div", "Người điều khiển · " + at, "speaker"),
    element("div", phrase, "bubble"), element("div", "✓  Đã gửi lệnh tới xe", "receipt"));
  get("chat").append(entry);
  while (get("chat").children.length > HISTORY_LIMIT) get("chat").firstChild.remove();
  get("chat").scrollTop = get("chat").scrollHeight;
}

function update(next) {
  const old = previous;
  previous = next;
  receivedAt = Date.now();
  // The first message, or a restarted remote, only sets the starting point.
  if (!old || next.uptime_ms < old.uptime_ms) {
    entry = null;
    log(remote, "Bắt đầu nhận dữ liệu từ tay cầm");
    log(car, next.link ? "Đã kết nối với xe" : "Chưa kết nối với xe");
    return render();
  }
  const [name, phrase] = commands[next.command] || commands.stop;
  if (next.command_id !== old.command_id) {
    log(remote, `${sources[next.source]} · ${name}` + (next.speed ? ` · Tốc độ đặt ${next.speed}/255` : ""));
    entry = null;
    if (next.source === "voice") voiceEntry(phrase);
  }
  if (next.link !== old.link) log(car, next.link ? "Đã kết nối với xe" : "Mất kết nối với xe");
  if (next.link) {
    if (next.moving && !old.moving) {
      log(car, "Xe bắt đầu chạy");
      if (entry) entry.append(element("div", "Xe đã áp dụng lệnh · " + name, "receipt"));
    }
    if (!next.moving && old.moving) log(car, "Xe đã dừng");
    if (next.blocked && (!old.blocked || obstacleText(next) !== obstacleText(old))) {
      log(car, "Phát hiện vật cản " + obstacleText(next));
    }
    if (!next.blocked && old.blocked) log(car, "Đã hết vật cản");
    if (next.estop && !old.estop) log(car, "Xe dừng khẩn cấp");
    if (!next.estop && old.estop) log(car, "Đã bỏ dừng khẩn cấp");
  }
  render();
}

function startLive() {
  history = [];
  entry = null;
  get("restart").hidden = get("pause").hidden = true;
  get("switch").textContent = "Xem bản demo";
  get("switch").href = "?demo";
  get("switch").hidden = false;
  get("diagram-title").textContent = "Sơ đồ xe với dữ liệu thật từ tay cầm";
  get("listen").textContent = "Nói “Hi ESP” rồi đọc lệnh vào tay cầm";
  const stream = new EventSource("events");
  stream.onopen = () => { serverUp = true; render(); };
  stream.onerror = () => { serverUp = false; render(); };
  stream.addEventListener("status", event => {
    remoteOffline = event.data === "offline";
    render();
  });
  stream.addEventListener("telemetry", event => {
    try {
      update(JSON.parse(event.data));
    } catch (error) {
      console.error("Bad telemetry", event.data, error);
    }
  });
  setInterval(render, 1000);
  render();
}

if (live) startLive();
