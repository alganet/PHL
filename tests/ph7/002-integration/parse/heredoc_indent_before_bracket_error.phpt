--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc indentation error comes before a bracket error after it
--FILE--
<?php
$cases = [
    "<<<end\na\n end);",
    "echo [<<<end\n\tx\n\t \tend];",
    "<<<end\n  a\n  end);",
    "echo <<<end\n  ok\n  end;",
];
$dir = sys_get_temp_dir() . '/phl-hdbr-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo json_encode($src), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
"<<<end\na\n end);" => [Parse error: Invalid body indentation level (expecting an indentation level of at least 1) @3] 255
"echo [<<<end\n\tx\n\t \tend];" => [Parse error: Invalid indentation - tabs and spaces cannot be mixed @3] 255
"<<<end\n  a\n  end);" => [Parse error: Unmatched ')' @4] 255
"echo <<<end\n  ok\n  end;" => [ok] 0
