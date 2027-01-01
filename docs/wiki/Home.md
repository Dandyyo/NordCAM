NordCAM makes NC programs for turning and milling on the **Mazak Integrex i-450H S**. It runs on Linux and Windows. This wiki has every function, and how to use it.

![Turning in the simulation](images/simulation.png)

> [!CAUTION]
> No NC program from NordCAM has been tried on the machine yet. Read the program, and dry-run it without a workpiece first.

## New here

1. [Getting started](Getting-started): install it, and choose the language and the settings.
2. [Your first part](Your-first-part): a shaft with a thread, from an empty window to an NC program.
3. [The window](The-window): what the lists, palettes and signs mean.

## The way of working

| Step | What you do | Read |
|---|---|---|
| 1 | Describe the stock and the chuck | [Document and stock](Document-and-stock), [Chucks and jaws](Chucks-and-jaws) |
| 2 | Import a model, or draw the shape | [Import and align a model](Import-and-align-a-model), [Draw geometry](Draw-geometry) |
| 3 | Make the tools, or take them from the library | [Turning tools](Turning-tools), [Milling tools](Milling-tools), [Library](Library) |
| 4 | Choose a process, select the shape, and press **Do It** | [Processes and operations](Processes-and-operations) |
| 5 | Simulate, and look at the warnings | [Simulation](Simulation), [Collision and other checks](Collision-and-other-checks) |
| 6 | Make the NC program | [NC program](NC-program) |

## What do you want to do?

### Turning

| I want to | Read |
|---|---|
| Face off, or remove stock in many cuts | [Rough](Rough) |
| Cut to size along the shape | [Contour](Contour) |
| Make a groove, with or without dynamic cuts | [Groove](Groove) |
| Cut a thread | [Thread](Thread-turning) |
| Drill or centre drill on the centre line | [Drill on the centre line](Drill-on-the-centre-line) |
| Part the workpiece off | [Cut-off](Cut-off) |
| Decide how the tool goes in and out | [Way in and out](Way-in-and-out) |
| Put in my own G-code | [Add G-code](Add-G-code) |

### Milling

| I want to | Read |
|---|---|
| Choose the plane, tilt the head, or turn with the C axis | [Milling](Milling) |
| Drill, tap, ream or bore beside the centre line | [Holes](Holes-with-the-milling-spindle) |
| Get all the operations for a hole at once | [Hole recipe](Hole-recipe) |
| Mill along a shape | [Contour](Contour-milling) |
| Clear a pocket, a face or an open area | [Rough](Rough-milling) |
| Clear it with an even load on the cutter | [Dynamic](Dynamic-milling) |
| Clear everything outside a model | [Clear a model](Clear-a-model) |
| Finish curved faces | [3D](3D-milling) |
| Mill a thread | [Thread](Thread-milling) |
| Find out if the tool broke | [Tool check](Tool-check) |

### The job around it

| I want to | Read |
|---|---|
| Select holes, pockets and faces on a model | [Select on a model](Select-on-a-model) |
| Choose where a cut starts and ends, and on which side | [Markers and sides](Markers-and-sides) |
| Move the part to the second spindle | [Two spindles](Two-spindles) |
| Draw my own soft jaws | [Chucks and jaws](Chucks-and-jaws) |
| Build or change a model | [Solids and sheets](Solids-and-sheets) |
| Work in other planes, or keep drawings apart | [Workgroups and coordinate systems](Workgroups-and-coordinate-systems) |
| Use my own speeds and feeds | [Cutting data](Cutting-data) |
| Use the same processes again | [Groups and start values](Process-groups-and-start-values) |
| Print a sheet for the machine | [Job report](Job-report) |
| Find an older version of a part | [Files and versions](Files-and-versions) |

## Look up

| Page | What it has |
|---|---|
| [Menus](Menus) | Every menu choice, and what it does |
| [Keys and mouse](Keys-and-mouse) | Every key |
| [Messages](Messages) | What a warning means, and what to do |
| [Limitations](Limitations) | What NordCAM cannot do, and what has not been tried |
| [Machine definition](Machine-definition) | Axes, chucks, coolant and codes of a machine |
| [Post processors](Post-processors) | Change what the program looks like |
| [Post reference](Post-reference) | Every function, value and code in the post |
| [Building from source](Building-from-source) | Build the newest version yourself |

This wiki follows the newest code, so it can describe more than the last release has. The [revision history](https://github.com/Dandyyo/NordCam/blob/main/docs/revision-history.md) says what came when.
