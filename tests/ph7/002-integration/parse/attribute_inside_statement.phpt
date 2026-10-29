--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group inside a label, goto, global, use statement or construct call is php's parse error at its `#[`
--FILE--
<?php
$dir = sys_get_temp_dir() . "/phl-stattr-" . getmypid();
@mkdir($dir);
foreach ([
    "a #[A] : echo 1;",
    "goto #[A] a; a:",
    "global #[A] \$a;",
    "unset #[A] (\$a);",
    "isset #[A] (\$a);",
    "exit #[A] (1);",
    "use C\\D #[A] as E;",
    "use C\\D, #[A] E;",
    "use C\\{D, #[A] E};",
    "use function #[A] f;",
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
Parse error: syntax error, unexpected token "#[" @2
Parse error: syntax error, unexpected token "#[", expecting identifier @2
Parse error: syntax error, unexpected token "#[", expecting variable or "$" @2
Parse error: syntax error, unexpected token "#[", expecting "(" @2
Parse error: syntax error, unexpected token "#[", expecting "(" @2
Parse error: syntax error, unexpected token "#[" @2
Parse error: syntax error, unexpected token "#[", expecting "," or ";" @2
Parse error: syntax error, unexpected token "#[", expecting identifier or fully qualified name or namespaced name @2
Parse error: syntax error, unexpected token "#[", expecting "}" @2
Parse error: syntax error, unexpected token "#[", expecting identifier or fully qualified name or namespaced name @2
