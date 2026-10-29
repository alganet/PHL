--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bare `exit` inside an expression is php's exit() called with no argument, and takes no operand of its own
--FILE--
<?php
$cases = [
    '$ok = 0; $ok or die; echo "unreached";',
    '$ok = 1; $ok or die; echo "went on";',
    '$ok = 0; $ok || exit; echo "unreached";',
    '$f = fn() => exit; echo "a"; $f(); echo "unreached";',
    'echo 1 ? exit : 2; echo "unreached";',
    'echo match (1) { 1 => exit }; echo "unreached";',
    'register_shutdown_function(function () { echo "shutdown"; }); 0 or exit;',
    'echo "x" . exit; echo "unreached";',
    'exit . "y"; echo "unreached";',
];
$dir = sys_get_temp_dir() . '/phl-bareexit-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
foreach (['exit 1;', 'die "x";', 'exit $a;', 'exit[0];', '$z = exit [1];', 'exit !1;'] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
$ok = 0; $ok or die; echo "unreached"; => [] 0
$ok = 1; $ok or die; echo "went on"; => [went on] 0
$ok = 0; $ok || exit; echo "unreached"; => [] 0
$f = fn() => exit; echo "a"; $f(); echo "unreached"; => [a] 0
echo 1 ? exit : 2; echo "unreached"; => [] 0
echo match (1) { 1 => exit }; echo "unreached"; => [] 0
register_shutdown_function(function () { echo "shutdown"; }); 0 or exit; => [shutdown] 0
echo "x" . exit; echo "unreached"; => [] 0
exit . "y"; echo "unreached"; => [] 0
"exit 1;": syntax error, unexpected integer "1"
"die \"x\";": syntax error, unexpected double-quoted string "x"
"exit $a;": syntax error, unexpected variable "$a"
"exit[0];": syntax error, unexpected token "["
"$z = exit [1];": syntax error, unexpected token "["
"exit !1;": syntax error, unexpected token "!"
