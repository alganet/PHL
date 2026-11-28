--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Code compiled again by each eval() frees the records its loops and tries own when it returns
--FILE--
<?php
/* Each eval() compiles its code again and frees it when it returns: the records
 * its loops and its tries own go with it. */
$codes = [
    'foreach'  => '$s = 0; foreach ([1, 2, 3] as $v) { $s += $v; } return $s;',
    'try'      => 'try { $s = 1; } catch (Exception $e) { $s = 2; } return $s;',
    'caught'   => 'try { throw new Exception("x"); } catch (LogicException $l) { $s = 0; } catch (Exception $e) { foreach ([1] as $v) { $s = $v; } } return $s;',
    'finally'  => 'try { $s = 3; } finally { $s++; } return $s;',
    'nested'   => 'foreach ([1, 2] as $a) { try { try { $s = $a; } catch (Error $e) {} } catch (Exception $e) {} } return $s;',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 100; $i++) { $r = eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 1000; $i++) { $r = eval($code); }
    $per = (memory_get_usage() - $m0) / 1000;
    echo $name, ': ', $r, ' ', $per < 768 ? "bounded" : "grows", "\n";
}
--EXPECT--
foreach: 6 bounded
try: 1 bounded
caught: 1 bounded
finally: 4 bounded
nested: 2 bounded
