--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A private final constructor stays final for a subclass; a private final method does not
--FILE--
<?php
$cases = [
    'class B { private final function __construct() {} } class E extends B { function __construct() {} } echo "not reached";',
    'class B { private final function __CONSTRUCT() {} } class E extends B { function __construct() {} }',
    'class B { private final function __construct() {} } class E extends B { private function __construct() {} }',
    'class B { private final function __construct() {} } class E extends B {} echo "inherits fine\\n";',
    'class B { private final function foo() {} } class E extends B { function foo() {} } echo "private final method is not final\\n";',
    'class B { private function __construct() {} } class E extends B { function __construct() {} } echo "private ctor overridable\\n";',
    'class B { final function foo() {} } class E extends B { function FOO() {} }',
];
$dir = sys_get_temp_dir() . '/phl-finalctor-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
class B { private final function __construct() {} } class E extends B { function __construct() {} } echo "not reached"; => [Fatal error: Cannot override final method B::__construct() @2|Stack trace:|#0 {main}] 255
class B { private final function __CONSTRUCT() {} } class E extends B { function __construct() {} } => [Fatal error: Cannot override final method B::__construct() @2|Stack trace:|#0 {main}] 255
class B { private final function __construct() {} } class E extends B { private function __construct() {} } => [Fatal error: Cannot override final method B::__construct() @2|Stack trace:|#0 {main}] 255
class B { private final function __construct() {} } class E extends B {} echo "inherits fine\n"; => [inherits fine] 0
class B { private final function foo() {} } class E extends B { function foo() {} } echo "private final method is not final\n"; => [Warning: Private methods cannot be final as they are never overridden by other classes @2|private final method is not final] 0
class B { private function __construct() {} } class E extends B { function __construct() {} } echo "private ctor overridable\n"; => [private ctor overridable] 0
class B { final function foo() {} } class E extends B { function FOO() {} } => [Fatal error: Cannot override final method B::FOO() @2|Stack trace:|#0 {main}] 255
