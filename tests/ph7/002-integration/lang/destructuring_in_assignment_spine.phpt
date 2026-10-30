--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructuring assignment after a binary operator binds to the pattern
--FILE--
<?php
if (false !== [$a, $b] = [1, 2]) {
    echo $a + $b, "\n";
}
$r = true && [$c, [$d, $e]] = [1, [2, 3]];
var_dump($r, $c, $d, $e);
$i = 0;
$data = [[1, 2], [3, 4]];
while (null !== ($row = $data[$i++] ?? null) && list($p, $q) = $row) {
    echo $p + $q, " ";
}
echo "\n";
$s = 1 && !@["k" => $v] = ["k" => "x"];
var_dump($s, $v);
$cases = [
    '$x = 1 + [$a, $b] = [1, 2];',
    '$r = true && [$a] += [7];',
    '$r = true && ([$a]) = [7];',
    '$r = 1 + [1, 2] = [3];',
];
$dir = sys_get_temp_dir() . '/phl-listinspine-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", $out[0] ?? '', "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
3
bool(true)
int(1)
int(2)
int(3)
3 7 
bool(false)
string(1) "x"
$x = 1 + [$a, $b] = [1, 2]; => [Fatal error: Uncaught TypeError: Unsupported operand types: int + array @2] 255
$r = true && [$a] += [7]; => [Parse error: syntax error, unexpected token "+=" @2] 255
$r = true && ([$a]) = [7]; => [Parse error: syntax error, unexpected token "=" @2] 255
$r = 1 + [1, 2] = [3]; => [Fatal error: Assignments can only happen to writable values @2] 255
