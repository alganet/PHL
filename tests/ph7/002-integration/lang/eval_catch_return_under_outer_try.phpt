--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return from a catch or finally inside eval() returns from the eval, also when the eval is written inside a try
--FILE--
<?php
/* eval() and include share the caller's frame; a try open around them must not
 * take the return their own catch or finally makes. */
$codes = [
  'catch-return'   => 'try { throw new Exception("a"); } catch (Exception $e) { return "c"; }',
  'finally-return' => 'try { throw new Exception("a"); } catch (Exception $e) { $x = 1; } finally { return "f"; }',
  'catch+finally'  => 'try { throw new Exception("a"); } catch (Exception $e) { return "c"; } finally { echo "[fin]"; }',
  'try-return-fin' => 'try { return "t"; } finally { echo "[fin]"; }',
  'nested-eval'    => 'try { return eval(\'try { throw new Exception(1); } catch (Exception $e) { return "inner"; }\') . "+outer"; } catch (Exception $e) { return "no"; }',
  'rethrow'        => 'try { throw new Exception("a"); } catch (Exception $e) { throw new LogicException("re"); }',
  'catch-continues'=> 'try { throw new Exception("a"); } catch (Exception $e) { $r = "cc"; } return $r;',
];
foreach ($codes as $name => $code) {
    try { $v = eval($code); echo "$name: got ", var_export($v, true), "\n"; }
    catch (Exception $x) { echo "$name: outer ", get_class($x), "\n"; }
    finally { echo "$name: outer-fin\n"; }
}
function f($code) { try { $v = eval($code); return "f:" . $v; } catch (Exception $x) { return "f-outer"; } }
foreach ($codes as $name => $code) echo $name, ' => ', f($code), "\n";
function &r() { static $s = 'S'; try { $v = eval('try { throw new Exception(1); } catch (Exception $e) { return 9; }'); $s .= $v; return $s; } catch (Exception $x) { return $s; } }
$q = &r(); echo "ref: $q\n";
try { throw new Exception('o'); } catch (Exception $e) { $v = eval('try { throw new Exception(1); } catch (Exception $e2) { return "in-catch"; }'); echo "from catch: $v\n"; }
echo "end\n";
--EXPECT--
catch-return: got 'c'
catch-return: outer-fin
finally-return: got 'f'
finally-return: outer-fin
[fin]catch+finally: got 'c'
catch+finally: outer-fin
[fin]try-return-fin: got 't'
try-return-fin: outer-fin
nested-eval: got 'inner+outer'
nested-eval: outer-fin
rethrow: outer LogicException
rethrow: outer-fin
catch-continues: got 'cc'
catch-continues: outer-fin
catch-return => f:c
finally-return => f:f
catch+finally => [fin]f:c
try-return-fin => [fin]f:t
nested-eval => f:inner+outer
rethrow => f-outer
catch-continues => f:cc
ref: S9
from catch: in-catch
end
