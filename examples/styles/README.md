# Styles

You can make your own style: a small `.qml` file that sets how knobs, faders and sliders look and, optionally, the interface colours. **New style…** writes one to `Music/Halfstar Studio/Styles` and opens it; **Import a style…** copies a file there. Example: [`Night console.qml`](Night%20console.qml).

```qml
import Halfstar.Style 1.0

Style {
    name: "Night console"
    knob: "analog"; fader: "analog"; slider: "analog"   // or "flat"
    glass: false                                        // true: rounder controls, translucent menus
    knobCap: "#1e2a3a"; faderCap: "#6d7f99"
    accent: "#ff9f1a"        // also: window, panel, panelAlt, field, border, text, textDim, control, menu
}
```
