--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return or exit at a unit's top level ends its loops, destructing a walked temporary there
--FILE--
<?php
class Walked {
    public $a = 1;
    function __construct(public $n) {}
    function __destruct() {
        echo "destruct {$this->n} from line ", debug_backtrace()[0]['line'] ?? '-', "\n";
    }
}
register_shutdown_function(function () { echo "shutdown function\n"; });
$inc = tempnam(sys_get_temp_dir(), 'phl');
file_put_contents($inc, '<?php
foreach (new Walked("include") as $v) {
    foreach ([1, 2] as $w) {
        return;
    }
}
');
include $inc;
unlink($inc);
echo "after include\n";
eval('foreach (new Walked("eval") as $v) {
    return;
}');
echo "after eval\n";
foreach (new Walked("main") as $v) {
    foreach ([1, 2] as $w) {
        exit;
    }
}
?>
--EXPECT--
destruct include from line 4
after include
destruct eval from line 2
after eval
destruct main from line 27
shutdown function
