--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A set hook's parameter type an autoloader decides is checked where the class links
--DESCRIPTION--
A set hook's parameter must accept every value the property holds. When the
classes that decide it are not loaded at compile time, php links the class
where its declaration runs: it autoloads the property's type, then the
parameter's, and refuses a pair that does not hold -- or stays unresolved --
naming the class's line. A union holding the property's type needs no lookup.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-hook-variance-' . getmypid();
@mkdir($dir);
$cases = [
    'narrower parameter, autoloaded' => ['Bar extends Foo', 'Foo', 'Bar'],
    'unrelated parameter, autoloaded' => ['Bar', 'Foo', 'Bar'],
    'wider parameter, autoloaded' => ['Bar extends Foo', 'Bar', 'Foo'],
    'union holding the property type' => ['Bar', 'Foo', 'Foo|Bar'],
];
$n = 0;
foreach ($cases as $what => [$bar, $prop, $param]) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\nspl_autoload_register(function (\$c) { echo \"autoload \$c\\n\"; if (\$c === 'Foo') { class Foo {} } if (\$c === 'Bar') { class $bar {} } });\nclass C {\n    public $prop \$x {\n        set($param \$v) { echo \"set\\n\"; }\n    }\n}\necho \"declared\\n\";\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($file) . ' 2>&1', $out);
    $text = preg_replace('/ in \S+ on line (\d+)/', ' on line $1', implode("\n", $out));
    echo "-- $what\n", trim($text), "\n";
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
-- narrower parameter, autoloaded
autoload Foo
autoload Bar

Fatal error: Type of parameter $v of hook C::$x::set must be compatible with property type on line 3
Stack trace:
#0 {main}
-- unrelated parameter, autoloaded
autoload Foo
autoload Bar

Fatal error: Type of parameter $v of hook C::$x::set must be compatible with property type on line 3
Stack trace:
#0 {main}
-- wider parameter, autoloaded
autoload Bar
autoload Foo
declared
-- union holding the property type
declared
