--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
auto_prepend_file and auto_append_file run around the main script
--DESCRIPTION--
php requires the prepend file before the main script and the append file
after it, in the global scope. exit() or an exception nothing handled ends the
request before the append file; one a handler took does not, and an exception
escaping the prepend file ends it before the main script. Both are
php.ini/-d directives that ini_set() cannot change.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-autofile-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/pre.php", "<?php echo 'pre ', basename(__FILE__), \"\\n\"; \$p = 1; function fpre() { return 'fpre'; }\n");
file_put_contents("$dir/app.php", "<?php echo 'app ', \$m ?? '-', \"\\n\";\n");
file_put_contents("$dir/throws.php", "<?php echo \"pre throws\\n\"; throw new Exception('p');\n");
$cases = [
    'echo "main ", $p, " ", fpre(), "\n"; $m = 2; echo count(get_included_files()), "\n"; var_dump(ini_set("auto_prepend_file", "x"));',
    'echo "main\n"; exit(3);',
    'echo "main\n"; throw new Exception("x");',
    'set_exception_handler(function ($e) { echo "handled\n"; }); echo "main\n"; throw new Exception("x");',
    'echo "main\n";',
];
$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $pre = $n == count($cases) ? "$dir/throws.php" : "$dir/pre.php";
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0'
        . ' -d auto_prepend_file=' . escapeshellarg($pre)
        . ' -d auto_append_file=' . escapeshellarg("$dir/app.php")
        . ' ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $text = preg_replace('/ in \S+(:\d+| on line \d+)/', '', implode("\n", $out));
    echo $src, "\n    ", str_replace("\n", "\n    ", trim($text)), "\n    exit $rc\n";
    unlink($file);
}
unlink("$dir/pre.php");
unlink("$dir/app.php");
unlink("$dir/throws.php");
rmdir($dir);
?>
--EXPECT--
echo "main ", $p, " ", fpre(), "\n"; $m = 2; echo count(get_included_files()), "\n"; var_dump(ini_set("auto_prepend_file", "x"));
    pre pre.php
    main 1 fpre
    2
    bool(false)
    app 2
    exit 0
echo "main\n"; exit(3);
    pre pre.php
    main
    exit 3
echo "main\n"; throw new Exception("x");
    pre pre.php
    main
    
    Fatal error: Uncaught Exception: x
    Stack trace:
    #0 {main}
      thrown
    exit 255
set_exception_handler(function ($e) { echo "handled\n"; }); echo "main\n"; throw new Exception("x");
    pre pre.php
    main
    handled
    app -
    exit 0
echo "main\n";
    pre throws
    
    Fatal error: Uncaught Exception: p
    Stack trace:
    #0 {main}
      thrown
    exit 255
