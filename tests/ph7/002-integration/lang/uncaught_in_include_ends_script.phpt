--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught throw inside an included file, eval or include_once ends the script; a catch or finally around it still runs
--FILE--
<?php
// Each case runs in a child interpreter: the event under test ends the script.
$dir = sys_get_temp_dir() . '/phl_unc_' . getmypid();
@mkdir($dir);
file_put_contents("$dir/inc.php", "<?php\nthrow new Error('boom');\n");
$cases = [
    'include'      => 'var_dump(include __DIR__ . "/inc.php");',
    'require'      => 'require __DIR__ . "/inc.php";',
    'include_once' => '$r = include_once __DIR__ . "/inc.php";',
    'in closure'   => '$i = function () { return include __DIR__ . "/inc.php"; }; $i();',
    'eval'         => 'eval("throw new Error(\'e\');");',
    'caught'       => 'try { include __DIR__ . "/inc.php"; } catch (Error $e) { echo "caught ", $e->getMessage(), "\n"; }',
    'finally'      => 'function f() { try { include __DIR__ . "/inc.php"; } finally { echo "finally\n"; } } f();',
];
foreach ($cases as $name => $code) {
    file_put_contents("$dir/main.php", "<?php\nregister_shutdown_function(function () { echo \"shutdown\\n\"; });\n$code\necho \"AFTER\\n\";\n");
    $out = (string) shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=0 -d log_errors=0 ' . escapeshellarg("$dir/main.php") . ' 2>&1');
    echo $name, ': ', str_replace("\n", '|', trim($out)), "\n";
}
unlink("$dir/inc.php"); unlink("$dir/main.php"); rmdir($dir);
--EXPECT--
include: shutdown
require: shutdown
include_once: shutdown
in closure: shutdown
eval: shutdown
caught: caught boom|AFTER|shutdown
finally: finally|shutdown
