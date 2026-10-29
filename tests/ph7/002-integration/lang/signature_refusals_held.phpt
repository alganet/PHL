--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter, scope-type or lexical-variable refusal in a signature is held, and the signature reads on for a later syntax error
--FILE--
<?php
$dir = sys_get_temp_dir() . "/phl-sigheld-" . getmypid();
@mkdir($dir);
foreach ([
    "\$g = static fn ( ... \$x = 1 , string int \$r ) => 1;",
    "function f(...\$x = 1) {}",
    "function g ( ) : static iterable { }",
    "function g ( ) : static { }",
    "\$f = function ( \$a , & \$b ) use ( \$b ) : ? { };",
    "\$f = function (\$b) use (\$b) {};",
] as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . " -n -l " . escapeshellarg("$dir/t.php") . " 2>&1", $out);
    foreach ($out as $line) {
        if (preg_match("/(Fatal error|Parse error): +(.*) in \\S+ on line (\\d+)/", $line, $m)) {
            echo $m[1], ": ", $m[2], " @", $m[3], "\n";
            break;
        }
    }
}
unlink("$dir/t.php");
rmdir($dir);
--EXPECT--
Parse error: syntax error, unexpected identifier "int", expecting variable @2
Fatal error: Variadic parameter cannot have a default value @2
Parse error: syntax error, unexpected identifier "iterable", expecting "{" @2
Fatal error: Cannot use "static" when no class scope is active @2
Parse error: syntax error, unexpected token "{" @2
Fatal error: Cannot use lexical variable $b as a parameter name @2
