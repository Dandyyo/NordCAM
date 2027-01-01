The machine can measure a milling tool after it has been used, to find out if it is broken. NordCAM writes the lines for it before the next tool change. The machine stops with an alarm when the tool differs too much.

![The tool check in a milling process](images/tool-check.png)

## How to use it

1. Open a milling process, and go to the **Speed and coolant** tab.
2. Under **Tool check**, tick **Check for a broken tool afterwards**.
3. Type **Largest difference (E)**: how much the tool may differ before the alarm.
4. Press **Do It**, or **Redo**.

All the milling processes have it. To have it on from the start, right-click the process and choose **[Use these settings for new processes](Process-groups-and-start-values#your-own-start-values)**.

## When the tool is checked

| The operations | The check |
|---|---|
| Several in a row with the same tool | Once, after the last of them. Ticking one of them is enough. |
| They have different differences | The smallest one counts |
| The tool comes back after another tool | It is checked again, if one of the operations there is ticked |

## What the machine does

1. The milling spindle and the coolant go off.
2. The tool goes home to the third reference point, and B goes to 0.
3. The sensor (TOOL EYE) comes out, and the tool is measured.
4. The sensor goes in, and the tool goes home again.
5. Optional stop (M1), and then the next tool.

The lines are in the [post reference](Post-reference#tool-check). The check is not shown in the simulation, and it is not in the total time.

> [!IMPORTANT]
> The control only uses E when bit 1 of parameter K281 is 1. Otherwise it uses parameter K20. It also uses K20 when E is larger than K20.

> [!CAUTION]
> The check has not been tried on the machine from NordCAM. Dry-run it the first time, and look at whether the tool has room for B0 at the third reference point.

## Set it up for the machine

**Document → Edit MDD… → Tool check** has the codes:

![The codes of the tool check](images/tool-check-codes.png)

| Field | On the i-450H S | What it is |
|---|---|---|
| **The machine can check the milling tools** | Ticked | Without it, the choice is not in the processes |
| **Code before the check** | M283 | Brings the sensor out |
| **The check, without E** | G136B1J9M1Q52 | The measuring. Leave E out, because it comes from the operation. |
| **Code after the check** | M284 | Puts the sensor back in |
| **Largest difference (E)** | 0.5 | What new processes start with |

A definition of the i-450H S from an older version gets this by itself. An own copy of the Mazak post needs the block `mill_check` from the new one.
