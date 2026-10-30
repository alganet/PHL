--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc closing marker indented with tabs and spaces mixed is refused
--FILE--
<?php
$cases = [
    "echo <<<END\n\t END;",
    "echo <<<'END'\n \tEND;",
    "echo <<<END\na\n\t \tb\n\t END;",
    "echo <<<END\n\t END;\n\$x = ;",
    "echo <<<END\n\tx\n\tEND;\necho \"|\\n\";",
];
$dir = sys_get_temp_dir() . '/phl-heredocmix-' . getmypid();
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
"echo <<<END\n\t END;" => [Parse error: Invalid indentation - tabs and spaces cannot be mixed @3] 255
"echo <<<'END'\n \tEND;" => [Parse error: Invalid indentation - tabs and spaces cannot be mixed @3] 255
"echo <<<END\na\n\t \tb\n\t END;" => [Parse error: Invalid indentation - tabs and spaces cannot be mixed @3] 255
"echo <<<END\n\t END;\n$x = ;" => [Parse error: Invalid indentation - tabs and spaces cannot be mixed @3] 255
"echo <<<END\n\tx\n\tEND;\necho \"|\\n\";" => [x|] 0
