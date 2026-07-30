import { r as reactExports, j as jsxRuntimeExports, A as ACHIEVEMENT_CATEGORY_ICONS, ab as TrophyIcon, ae as CornerTimers, ai as ReactDOM, aj as React, ak as ThemeProvider } from "./global-dcFi8LXM.js";
const ACH_VISIBLE_MS = 5e3;
function TimerOverlay() {
  const [achToasts, setAchToasts] = reactExports.useState([]);
  const rootRef = reactExports.useRef(null);
  reactExports.useEffect(() => {
    return window.api.achievements.onUnlocked((defs) => {
      const stamp = Date.now();
      setAchToasts((prev) => [...prev, ...defs.map((def, i) => ({ key: `${stamp}-${i}-${def.id}`, def }))]);
    });
  }, []);
  reactExports.useEffect(() => {
    if (achToasts.length === 0) return;
    const t = setTimeout(() => setAchToasts((prev) => prev.slice(1)), ACH_VISIBLE_MS);
    return () => clearTimeout(t);
  }, [achToasts]);
  reactExports.useEffect(() => {
    let clear;
    const onDown = () => {
      if (clear) clearTimeout(clear);
      window.api.overlay.setInteracting(true);
    };
    const onUp = () => {
      if (clear) clearTimeout(clear);
      clear = setTimeout(() => window.api.overlay.setInteracting(false), 600);
    };
    document.addEventListener("pointerdown", onDown, true);
    document.addEventListener("pointerup", onUp, true);
    return () => {
      document.removeEventListener("pointerdown", onDown, true);
      document.removeEventListener("pointerup", onUp, true);
      if (clear) clearTimeout(clear);
    };
  }, []);
  reactExports.useEffect(() => {
    const el = rootRef.current;
    if (!el) return;
    const report = () => window.api.overlay.resize(Math.ceil(el.getBoundingClientRect().height));
    report();
    const ro = new ResizeObserver(report);
    ro.observe(el);
    return () => ro.disconnect();
  }, []);
  reactExports.useEffect(() => {
    let ignoring = true;
    const setIgnore = (next) => {
      if (next === ignoring) return;
      ignoring = next;
      window.api.overlay.setIgnoreMouse(next);
    };
    const onMove = (event) => {
      const el = document.elementFromPoint(event.clientX, event.clientY);
      const overCard = !!el?.closest(".corner-timer, .timer-overlay__ach");
      setIgnore(!overCard);
    };
    const onLeave = () => setIgnore(true);
    window.api.overlay.setIgnoreMouse(true);
    window.addEventListener("mousemove", onMove);
    document.addEventListener("mouseleave", onLeave);
    return () => {
      window.removeEventListener("mousemove", onMove);
      document.removeEventListener("mouseleave", onLeave);
    };
  }, []);
  return /* @__PURE__ */ jsxRuntimeExports.jsxs("div", { className: "timer-overlay", ref: rootRef, children: [
    achToasts.map(({ key, def }) => {
      const CategoryIcon = ACHIEVEMENT_CATEGORY_ICONS[def.category];
      return /* @__PURE__ */ jsxRuntimeExports.jsxs("div", { className: "timer-overlay__ach", children: [
        /* @__PURE__ */ jsxRuntimeExports.jsxs("span", { className: "timer-overlay__ach-badge", children: [
          /* @__PURE__ */ jsxRuntimeExports.jsx(CategoryIcon, { size: 16 }),
          /* @__PURE__ */ jsxRuntimeExports.jsx("span", { className: "timer-overlay__ach-trophy", children: /* @__PURE__ */ jsxRuntimeExports.jsx(TrophyIcon, { size: 9 }) })
        ] }),
        /* @__PURE__ */ jsxRuntimeExports.jsxs("span", { className: "timer-overlay__ach-text", children: [
          /* @__PURE__ */ jsxRuntimeExports.jsx("span", { className: "timer-overlay__ach-label", children: "Achievement unlocked" }),
          /* @__PURE__ */ jsxRuntimeExports.jsx("span", { className: "timer-overlay__ach-title", children: def.title })
        ] })
      ] }, key);
    }),
    /* @__PURE__ */ jsxRuntimeExports.jsx(CornerTimers, { variant: "overlay", onOpenTimer: (kind, id) => void window.api.overlay.openTimer(kind, id) })
  ] });
}
ReactDOM.createRoot(document.getElementById("overlay-root")).render(
  /* @__PURE__ */ jsxRuntimeExports.jsx(React.StrictMode, { children: /* @__PURE__ */ jsxRuntimeExports.jsx(ThemeProvider, { children: /* @__PURE__ */ jsxRuntimeExports.jsx(TimerOverlay, {}) }) })
);
