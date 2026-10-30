--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught exception is reported at its own file and line
--FILE--
<?php
$cases = [
    'class a extends Exception { function __construct() { $this->file = ""; } } throw new a;',
    'class a extends Exception { function __construct() { $this->line = 0; } } throw new a;',
    'class a extends Exception { function __construct() { $this->file = ""; $this->line = 0; parent::__construct("m"); } } register_shutdown_function(function () { $e = error_get_last(); echo json_encode([$e["file"], $e["line"]]), "\n"; }); throw new a;',
    'class a extends Exception { function __construct() { $this->file = "elsewhere.php"; $this->line = 7; } } throw new a;',
];
$dir = sys_get_temp_dir() . '/phl-uncfile-' . getmypid();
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
class a extends Exception { function __construct() { $this->file = ""; } } throw new a; => [Fatal error: Uncaught a in :2|Stack trace:|#0 {main}|  thrown @2] 255
class a extends Exception { function __construct() { $this->line = 0; } } throw new a; => [Fatal error: Uncaught a @0|Stack trace:|#0 {main}|  thrown @0] 255
class a extends Exception { function __construct() { $this->file = ""; $this->line = 0; parent::__construct("m"); } } register_shutdown_function(function () { $e = error_get_last(); echo json_encode([$e["file"], $e["line"]]), "\n"; }); throw new a; => [Fatal error: Uncaught a: m in :0|Stack trace:|#0 {main}|  thrown @0|["Unknown",0]] 255
class a extends Exception { function __construct() { $this->file = "elsewhere.php"; $this->line = 7; } } throw new a; => [Fatal error: Uncaught a @7|Stack trace:|#0 {main}|  thrown @7] 255
