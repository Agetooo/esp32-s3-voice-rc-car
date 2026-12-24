"use strict";
const get = id => document.getElementById(id);
const remote = "Tay điều khiển";
const car = "Xe";
const turnStart = 17;
const turnDurationSeconds = 2;
// Every event in this preview is local. Times are relative to playback start.
const events = [
  [0, car, "Xe sẵn sàng", "ready"],
  [1, remote, "Đã nghe “Hi ESP”", "wake"],
  [3, remote, "Đã nhận diện “Move forward”", "phrase", "Move forward"],
  [4, car, "Xe đã áp dụng lệnh · Tiến", "apply", "↑  ĐANG TIẾN"],
  [8, car, "Phát hiện vật cản phía trước · Xe đã dừng", "obstacle", "front"],
  [12, car, "Vùng phía trước đã thông thoáng", "clear", "front"],
  [14, remote, "Đã nghe “Hi ESP”", "wake"],
  [16, remote, "Đã nhận diện “Turn left”", "phrase", "Turn left"],
  [turnStart, car, `Xe đã áp dụng lệnh · Rẽ trái (${turnDurationSeconds} giây)`, "apply", "↰  ĐANG RẼ TRÁI"],
  [turnStart + turnDurationSeconds, car, `Hết ${turnDurationSeconds} giây rẽ · Xe đã dừng`, "stop"],
  [21, remote, "Đã nghe “Hi ESP”", "wake"],
  [23, remote, "Đã nhận diện “Move backward”", "phrase", "Move backward"],
  [24, car, "Xe đã áp dụng lệnh · Lùi", "apply", "↓  ĐANG LÙI"],
  [26, car, "Phát hiện vật cản phía sau · Xe đã dừng", "obstacle", "rear"],
  [30, car, "Vùng phía sau đã thông thoáng", "clear", "rear"]
];
let elapsed, start, timer, history, entry;
function element(tag, value, className) {
  const node = document.createElement(tag);
  node.textContent = value;
  if (className) node.className = className;
  return node;
}
function renderLog() {
  const rows = get("rows");
  rows.replaceChildren();
  for (const [at, source, text] of history) {
    if (get("filter").selectedIndex && get("filter").value !== source) continue;
    const row = rows.insertRow();
    for (const value of [at, source, text]) row.insertCell().textContent = value;
  }
}
function dispatch([second, source, text, kind, value]) {
  const at = new Date(start + second * 1000).toLocaleTimeString("vi-VN", {hour12:false});
  history.unshift([at, source, text]);
  if (kind === "wake") get("listen").textContent = "Đã nghe “Hi ESP” · Mời nói lệnh";
  if (kind === "phrase") {
    get("listen").textContent = "Đang chờ “Hi ESP”";
    entry = element("div", "", "entry");
    entry.append(element("div", "Người điều khiển · " + at, "speaker"),
      element("div", value, "bubble"), element("div", "✓  Đã nhận diện lệnh", "receipt"));
    get("chat").append(entry);
  }
  if (kind === "apply") {
    entry.append(element("div", text, "receipt"));
    get("movement").textContent = value;
    showVehicleEvent();
  }
  if (kind === "obstacle" || kind === "stop") {
    get("movement").textContent = "■  ĐÃ DỪNG";
    showVehicleEvent(text, kind === "obstacle");
  }
  if (kind === "clear" || kind === "ready") {
    showVehicleEvent(text);
  }
  if (kind === "obstacle" || kind === "clear") {
    updateSensor(value, kind === "obstacle");
  }
  get("chat").scrollTop = get("chat").scrollHeight;
  renderLog();
}
function updateSensor(side, blocked) {
  get(side).classList.toggle("blocked", blocked);
  const label = side === "front" ? "Trước" : "Sau";
  get(side + "Label").textContent = label + (blocked ? " · Có vật cản" : " · Thông thoáng");
}
function showVehicleEvent(text = "", warning = false) {
  const notice = get("vehicle-event");
  notice.textContent = text;
  notice.classList.toggle("warning", warning);
}
function play() {
  get("pause").textContent = "Tạm dừng";
  timer = setInterval(() => {
    elapsed++;
    events.filter(event => event[0] === elapsed).forEach(dispatch);
    if (elapsed >= events[events.length - 1][0]) {
      clearInterval(timer);
      timer = null;
      get("pause").textContent = "Đã kết thúc";
      get("pause").disabled = true;
    }
  }, 1000);
}
function restart(offset = 0) {
  clearInterval(timer);
  elapsed = offset;
  start = Date.now() - offset * 1000;
  history = [];
  entry = null;
  get("chat").replaceChildren();
  updateSensor("front", false);
  updateSensor("rear", false);
  get("movement").textContent = "■  ĐÃ DỪNG";
  get("listen").textContent = "Đang chờ “Hi ESP”";
  get("pause").disabled = false;
  events.filter(event => event[0] <= offset).forEach(dispatch);
  play();
}
get("filter").onchange = renderLog;
get("restart").onclick = () => restart();
get("pause").onclick = () => {
  if (!timer) return play();
  clearInterval(timer);
  timer = null;
  get("pause").textContent = "Tiếp tục";
};
restart(4);
