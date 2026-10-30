--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructuring element that is no variable is refused in element order, ahead of a [] and list() mix after it
--FILE--
<?php
$cases = [
    'list ( "a" => "k" , "b" => [ $y , $z ] ) = $arr ;',
    '[ "a" => "k" , "b" => list( $y ) ] = $arr ;',
    'list ( 1, [ $y ] ) = $arr ;',
    'list ( $a, [ $y ], 1 ) = $arr ;',
    'list ( FOO ) = $arr ;',
    '[ $a, [ $b ] ] = [1, [2]]; echo $b, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-listorder-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
list ( "a" => "k" , "b" => [ $y , $z ] ) = $arr ; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
[ "a" => "k" , "b" => list( $y ) ] = $arr ; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
list ( 1, [ $y ] ) = $arr ; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
list ( $a, [ $y ], 1 ) = $arr ; => [Fatal error: Cannot mix [] and list() @2|Stack trace:|#0 {main}] 255
list ( FOO ) = $arr ; => [Fatal error: Assignments can only happen to writable values @2|Stack trace:|#0 {main}] 255
[ $a, [ $b ] ] = [1, [2]]; echo $b, "\n"; => [2] 0
