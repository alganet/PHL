--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fatal error runs no destructor of an object alive at that moment; an uncaught throw or exit() still runs them
--FILE--
<?php
// Each case runs in a child interpreter: the event under test ends the script.
$dir = sys_get_temp_dir() . '/phl_fdt_' . getmypid();
@mkdir($dir);
$head = '<?php
class D { function __construct(public $n) {} function __destruct() { echo "destruct {$this->n}\n"; } }
';
$cases = [
    // a fatal error: nothing alive at that moment destructs, wherever it is held
    'fatal'            => '$d = new D("global"); $a = [new D("array")]; $o = new stdClass; $o->p = new D("prop");
        function f() { $l = new D("local"); eval("function strlen() {}"); } f();',
    'class redeclare'  => '$d = new D("global"); class E {} eval("class E {}");',
    // objects the shutdown phase makes still destruct; one alive at the fatal does not, even when dropped
    'shutdown objects' => 'register_shutdown_function(function () { global $late, $d; echo "shutdown {$d->n}\n";
        $late = new D("late"); $tmp = new D("tmp"); $d = null; echo "dropped\n"; });
        $d = new D("early"); eval("function strlen() {}");',
    // a fatal inside a shutdown function ends that phase and the destructors too
    'fatal in shutdown' => '$d = new D("global"); register_shutdown_function(function () { echo "first\n"; eval("function strlen() {}"); });
        register_shutdown_function(function () { echo "second\n"; });',
    'fatal in destructor' => 'class F { function __destruct() { echo "F\n"; eval("function strlen() {}"); } }
        $a = new D("a"); $f = new F; $b = new D("b");',
    // an uncaught throwable and exit() are not fatal errors: the destructors run
    'uncaught'         => '$d = new D("global"); function f() { $l = new D("local"); throw new Exception("x"); } f();',
    'exit'             => '$d = new D("global"); exit(3);',
];
foreach ($cases as $name => $code) {
    file_put_contents("$dir/main.php", $head . $code . "\necho \"AFTER\\n\";\n");
    $lines = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=0 -d log_errors=0 ' . escapeshellarg("$dir/main.php") . ' 2>&1', $lines, $rc);
    echo $name, ': ', implode('|', $lines), " (exit $rc)\n";
}
unlink("$dir/main.php"); rmdir($dir);
--EXPECT--
fatal:  (exit 255)
class redeclare:  (exit 255)
shutdown objects: shutdown early|dropped|destruct tmp|destruct late (exit 255)
fatal in shutdown: AFTER|first (exit 255)
fatal in destructor: AFTER|destruct b|F (exit 255)
uncaught: destruct local|destruct global (exit 255)
exit: destruct global (exit 3)
