--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
#[\DelayedTargetValidation] leaves a repeated attribute the compiler's refusal
--FILE--
<?php
$cases = [
    '#[DelayedTargetValidation] #[NoDiscard] #[NoDiscard] class D {}',
    '#[DelayedTargetValidation] #[Attribute] #[Attribute] interface I {}',
];
$dir = sys_get_temp_dir() . '/phl-delayed-' . getmypid();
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
#[DelayedTargetValidation] #[NoDiscard] #[NoDiscard] class D {} => [Fatal error: Attribute "NoDiscard" must not be repeated @2|Stack trace:|#0 {main}] 255
#[DelayedTargetValidation] #[Attribute] #[Attribute] interface I {} => [Fatal error: Attribute "Attribute" must not be repeated @2|Stack trace:|#0 {main}] 255
