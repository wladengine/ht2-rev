# Hard Truck 2 — 0.1.0 Windows SDL3 source release

See the [build and optional resource instructions](../README.md). Launcher presets and optional artwork described below require a staged copy. No resources or binaries are bundled.

## Highlights

- **Easier to read on modern displays.** Menus and driving panels scale with the 4:3 playfield. The minimap has smoother roads and markers, and saves are easier to find by date.
- **More predictable traffic.** Cars and trucks leave room in queues, change lanes progressively and prefer the right lane when it is clear. Several of the most noticeable traffic jolts around Bukhta have been fixed.
- **A more useful dispatch kiosk.** Check nearby freight, see who is looking for work and find out when the next Ring race is due.
- **Classic handling with optional experiments.** Keyboard steering keeps the original feel. New night lighting, freight-race rules and Almazny terrain options are available from the launcher.

## Full change list

### Window, controls and recording

- The SDL3 window supports resizing and clears held controls on focus loss. Keyboard steering uses the original turn and return rates, including the separate Ctrl behaviour. Mapped controllers support analogue steering and independent throttle and brake axes.
- The launcher lets you change options for this copy and start the game. The Display tab offers windowed and borderless fullscreen modes, with a choice of render resolution up to 4K. Its Recording tab captures silent window video, frame timings and the steering, throttle and brake applied at each physics step. Each session gets its own folder with a copy of the starting profile.

### Saves and driving interface

- The newest saves appear first in the main menu, Load and Save. The two in-game dialogs also show the local date and time next to each name. Their wider panels retain the original metal trim.
- The dashboard, pager and lower message strip scale with the height of the playfield. F1–F3 begin below the upper strip so the instruments remain visible. Long pager messages scroll, and lower messages wrap in the space available beside open panels. Loading an active freight race shows your position when it is available.
- Enhanced fonts improve Cyrillic labels and numbers. Choose Terminus Bold or Classic Console Neue in the launcher. Lettering that is part of the original artwork keeps its original appearance. Minimap smoothing applies separately to roads, route lines and markers. The map also opens inside the mine.
- **F1 — Controls.** More room for long key assignments.
- **F2 — Standings.** A separate place column and a mouse scrollbar let you browse the full ranking. Your row stays at the nearest edge when your position is outside the visible list and moves with the table when it comes into view. The “Your place” line is easier to read.
- **F3 — Orders and truck.** The grid grows from one to three active loads. Each row shows the cargo, destination and payout. The account balance and truck model are easier to read.
- **F4 — Company.** Cash, fleet value, total and profit use thousands separators. Values sit centrally in their cells, and the totals have room for amounts above four billion.
- **Escape menu.** The pause menu, Controls, Sound and both confirmation dialogs scale together with their buttons and mouse hit areas.

### Dispatcher, services and messages

- The dispatch kiosk lists local freight and up to four of the highest-paying reachable offers from the two nearest other towns by road. “Looking for work” shows up to four available drivers at each of the two nearest hiring sites. A separate line shows the Ring status and countdown.
- The warehouse and roadside freight cards, driver hire and vehicle sale cards, workshop and fuel windows scale from the same reference and stay at the right edge of the driving field. The hire card shows whether a licence is available.
- Selecting a workshop upgrade immediately highlights it on the truck diagram and updates the total. Deselecting it restores the preview. At the fuel station, “Full” updates the litres and cost.
- Police and radar fines, cargo penalties, delivery and Ring rewards, mafia cards and radio conversations scale with the playfield. Long reasons wrap in the itemized fine. Delivery receipts fit the full cargo-condition percentage, and negotiation quotes are larger.

### Campaign, freight and traffic

- Delivery receipts show the percentage of cargo condition remaining. Refusing an incompatible Supercargo container leaves it available for one later pickup with a suitable body. Hitching an empty trailer between races preserves the completed-win streak.
- A newly hired driver with an empty vehicle chooses the first eligible pickup town by road distance. A driver already carrying a load continues that delivery. Ordinary and salary cargo payouts were also checked after swapping company vehicles.
- Traffic adjusts speed and bumper spacing for cars, rigid trucks and articulated rigs. Drivers wait for gaps when merging or overtaking, signal voluntary lane changes and return to a free right lane when there is space. The changes cover stop-and-go traffic, narrowing roads and braking on slopes.
- Around Bukhta, fixes cover cars jumping between neighbours, their first position when coming into view, blocked merges and reversing with a car close behind. Simultaneous turns from three lanes, opposing queues and traffic restored after loading were checked in recorded scenarios.

### Driving, world and graphics

- Steering, suspension, grip, axle load and body-motion fixes bring the tested drives closer to Steam 8.1. Arcade and Simulator retain their original handling targets. A collision fix keeps the contact point within the current movement step.
- Two previously noticeable loading pauses on the tested Almazny mine approach were reduced. Bukhta facility lighting holds up better when several lights compete for the renderer’s available slots.
- The effect queue makes room for important events such as tanker explosions. Wheel dust uses the current wheel motion, fixing the forward-moving puffs seen in the Almazny test.

## Enabled by default in the playtest configuration

- **Display and interface.** The supplied launcher opens the game in a 1600×1200 window. Supported scaled layouts use 1024×768 as their reference and preserve the centered 4:3 playfield in wider modes. Enhanced fonts use **Terminus Bold**, minimap smoothing is on, and F2 starts at **150%** at 1600×1200. The launcher offers **130%**, another face or the original game fonts.
- **Campaign and driving.** The traffic fixes, first-dispatch routing, save-list changes, cargo fixes and base engine improvements are active. Freight-race recruitment and rival acceleration use the classic rules. Almazny uses the original terrain, and the standard headlight and distance-based model detail settings are active.
- **Recording.** Off until you enable it under **Recording**. Video capture uses a local FFmpeg installation.

## Optional experiments

Enable these options in the launcher before starting the game. For a game already running, the changes apply on the next launch.

| Launcher option | What changes |
|---|---|
| **Gradual freight-race recruitment** | Drivers already carrying the order keep their jobs and their places. A fresh order can start with an open field. Later pickups may put rivals ahead of you, and additional drivers can join by loading before the offer closes. Added starters use eligible rigid trucks or cars for the cargo class. The Ring keeps its current rules. |
| **Vehicle-based freight-race pace** | Rivals plan their speed for the road to the destination. Acceleration depends on vehicle, gear and load, with no catch-up power bonus. **Manual gears** adds gear selection and clutch interruptions when this option is active. |
| **Experimental night lighting** | Each headlamp has its own beam. Choose halogen or xenon, boost the player’s dipped halogen, or combine full dipped and main beams. The night background can be darker outside towns while staying brighter in built-up areas. The improved lighting covers verges, signs, canyon walls and trees, and terrain can block the player’s beams. Frame cost varies with the scene and hardware. |
| **Longer views and highest model detail** | Longer views extend the drawing distance and show more distant trees around Almazny. Highest detail can be forced separately for scenery and vehicles. |
| **Almazny terrain** | Try a finer wheel-contact grid, smoothing for sharp folds or broader smoothing. The local detail option brings the visible surface closer to what the wheels contact and requires the finer grid. These modes use the existing terrain files. |

## Still in development

- **Race balance and the Ring.** The new freight rivals need more full-race playtesting across vehicles and loads. A scheduled Ring with AI invitations is still in testing. The kiosk reports the current campaign schedule.
- **Traffic and terrain.** Broader junction coverage, more detailed rival steering and handling, and longer Almazny replay checks are ongoing. The intermittent missing terrain around Yuzhny still needs a reliable reproduction.
- **Graphics and platforms.** The game runs on Windows with the existing Direct3D 7 renderer. A separate Windows playtest now draws player headlamps per pixel on roads and shoulders using Vulkan. The rest of the scene uses the existing renderer. Full renderer migration, wet-road reflections and persistent dust or fog remain open. Linux checks cover selected portable components. A Linux game build, wider physical controller and force-feedback checks, and the DirectPlay replacement remain future work.

Optional triplanar rock texturing in Almazny and near the mine exits works independently of terrain experiments. The hybrid Vulkan path includes optional terrain shadow maps and GPU vertex colors. Experimental road profiles and prepared Almazny terrain remain opt-in.
