--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval() of a try gives back what compiling it took
--DESCRIPTION--
Each eval() of new code compiles it anew. A try, its catch and finally clauses
and a loop each took compiler bookkeeping and a catch clause its class name, and
none of it was given back: ~160 B per try per compile for the rest of the run,
where php keeps nothing. The variable a catch binds lives in the eval's caller
and outlives the compile that named it.
--FILE--
<?php
$codes = [
    'catch'         => 'try { $z = 1; } catch (Exception $e) {}',
    'no variable'   => 'try { $z = 1; } catch (Exception) {}',
    'finally'       => 'try { $z = 1; } finally { $q = 2; }',
    'all three'     => 'try { $z = 1; } catch (LogicException | RuntimeException $e) {} finally {}',
    'thrown'        => 'try { throw new Exception("x"); } catch (Exception $e) {}',
    'loop in a try' => 'try { foreach ([1, 2] as $v) { while (false) {} } } catch (Error $e) {}',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 200; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { eval($code); }
    $per = (memory_get_usage() - $m0) / 4000;
    echo $name, ': ', $per < 16 ? 'bounded' : "grew $per per round", "\n";
}

/* the variable a catch in eval() binds stays in the caller */
unset($e);
eval('try { throw new DomainException("kept"); } catch (DomainException $caught) {}');
for ($i = 0; $i < 50; $i++) { eval('$other' . $i . ' = ' . $i . ';'); }
var_dump($caught->getMessage(), isset($other49), array_key_exists('caught', get_defined_vars()));
eval('try { throw new Exception("again"); } catch (Exception $caught) {}');
var_dump($caught->getMessage());

/* goto across a try still resolves after many compiles */
for ($i = 0; $i < 3; $i++) {
    echo eval('$n = 0; again: try { $n++; if ($n < 3) { goto again; } } finally { $n += 10; } return $n;'), "\n";
}
function viaEval() { return eval('for ($i = 0; $i < 2; $i++) { try { throw new Exception("in"); } catch (Exception $e) { $last = $e->getMessage() . $i; } } return $last;'); }
var_dump(viaEval(), viaEval());
--EXPECT--
catch: bounded
no variable: bounded
finally: bounded
all three: bounded
thrown: bounded
loop in a try: bounded
string(4) "kept"
bool(true)
bool(true)
string(5) "again"
22
22
22
string(3) "in1"
string(3) "in1"
