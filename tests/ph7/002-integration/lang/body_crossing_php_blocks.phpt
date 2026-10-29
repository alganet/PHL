--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method, closure or anonymous class whose body prints text across ?> and <?php runs
--FILE--
<?php
class View {
    public function render(array $items) { ?>
<ul>
<?php foreach ($items as $i): ?>
  <li><?= htmlspecialchars($i) ?></li>
<?php endforeach; ?>
</ul>
<?php echo __LINE__, "\n"; }
}
(new View)->render(['a', '<b>']);
$f = function ($x) { ?>[<?= $x ?>]<?php };
$f(1); $f(2);
echo "\n";
$o = new class { function h() { ?>anon<?php throw new Exception("e"); } };
try { $o->h(); } catch (Exception $e) { echo " line ", $e->getLine(), "\n"; }
array_map(function ($v) { ?><b><?= $v ?></b><?php }, [1, 2]);
echo "\n";
eval('class E { function f() { ?>evald<?php echo "!"; } }');
(new E)->f();
echo "\n", __LINE__, "\n";
?>
--EXPECT--
<ul>
  <li>a</li>
  <li>&lt;b&gt;</li>
</ul>
9
[1][2]
anon line 15
<b>1</b><b>2</b>
evald!
21
