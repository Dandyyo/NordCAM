**Add G-code** puts your own lines between the operations. It needs no tool.

## How to use it

1. Double-click an empty place in the process list, and choose **Add G-code**. Or drag it from **Machining**.
2. Type the lines.
3. Write a **Comment**, so that you know what it is for.
4. Press **Do It**, and drag the operation to its place in the list.

The lines are written as they are. NordCAM does not check them, does not simulate them, and does not change them from millimetres to inches. **Post** lists them under what is not checked.

Letters the control does not have are changed: Æ to AE, Ø to OE, Å to AA, and ⌀ to D.

## Lines around an operation

To have lines right before or after one operation, right-click it and choose **Operation data…**. Type them in **Lines before** and **Lines after**. They follow the operation when you move it.

To have the same lines in every program, such as at the start, [change the post processor](Post-processors) instead.

> [!CAUTION]
> The next operation starts as if your lines had changed nothing. If you move an axis, change the plane or turn something on, put it back in the same lines.
