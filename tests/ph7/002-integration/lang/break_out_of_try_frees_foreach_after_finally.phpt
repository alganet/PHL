--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
break 2 out of a try inside a foreach runs the finally before it ends the foreach walk
--FILE--
<?php
function g($n) { try { yield 1; yield 2; } finally { echo "fin $n\n"; } }
foreach ([1] as $x) { foreach (g('in') as $a) { try { break 2; } finally { echo "inner finally\n"; } } }
echo "after\n";
foreach ([1] as $x) { foreach (g('nt') as $a) { try { break 2; } catch (Exception $e) {} } }
echo "after nt\n";
foreach ([1] as $x) { foreach (g('ct') as $a) { try { throw new Exception; } catch (Exception $e) { break 2; } finally { echo "finally ct\n"; } } }
echo "after ct\n";
foreach ([1] as $x) { foreach (g('plain') as $a) { break 2; } }
echo "end\n";
--EXPECT--
inner finally
fin in
after
fin nt
after nt
finally ct
fin ct
after ct
fin plain
end
