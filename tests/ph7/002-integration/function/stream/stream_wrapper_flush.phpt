--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fflush() and a close after a write call a userland wrapper's stream_flush
--FILE--
<?php
class A {
    public $context;
    public $n;
    function stream_open($p, $m, $o, &$op) { $this->n = $p; return true; }
    function stream_read($c) { return ''; }
    function stream_eof() { return true; }
    function stream_write($d) { echo "write {$this->n}\n"; return strlen($d); }
    function stream_close() { echo "close {$this->n}\n"; }
}
class B extends A { function stream_flush() { echo "flush {$this->n}\n"; return false; } }
class C extends A { function stream_flush() { echo "flush {$this->n}\n"; return 1; } }
class Z extends C { function stream_write($d) { echo "write0 {$this->n}\n"; return 0; } }
foreach (['wa' => 'A', 'wb' => 'B', 'wc' => 'C', 'wz' => 'Z'] as $s => $c) {
    stream_wrapper_register($s, $c);
}
foreach (['wa', 'wb', 'wc', 'wz'] as $s) {
    $f = fopen("$s://x", 'w');
    var_dump(fflush($f));
    fwrite($f, "hi");
    var_dump(fflush($f));
    fwrite($f, "hi");
    fclose($f);
}
echo "-- close paths\n";
$f = fopen('wc://unwritten', 'w'); fclose($f);
$f = fopen('wc://empty', 'w'); fwrite($f, ''); fclose($f);
$f = fopen('wc://read', 'r+'); fwrite($f, 'x'); fread($f, 1); fclose($f);
$f = fopen('wc://unset', 'w'); fwrite($f, 'x'); unset($f);
function scope() { $f = fopen('wc://scope', 'w'); fwrite($f, 'x'); }
scope();
$f = fopen('wc://twice', 'w'); fwrite($f, 'x'); fflush($f); fflush($f); fclose($f);
$kept = fopen('wc://shutdown', 'w'); fwrite($kept, 'x');
$quiet = fopen('wc://quiet', 'w');
echo "end\n";
?>
--EXPECT--
bool(false)
write wa://x
bool(false)
write wa://x
close wa://x
flush wb://x
bool(false)
write wb://x
flush wb://x
bool(false)
write wb://x
flush wb://x
close wb://x
flush wc://x
bool(true)
write wc://x
flush wc://x
bool(true)
write wc://x
flush wc://x
close wc://x
flush wz://x
bool(true)
write0 wz://x
flush wz://x
bool(true)
write0 wz://x
close wz://x
-- close paths
close wc://unwritten
close wc://empty
write wc://read
flush wc://read
close wc://read
write wc://unset
flush wc://unset
close wc://unset
write wc://scope
flush wc://scope
close wc://scope
write wc://twice
flush wc://twice
flush wc://twice
close wc://twice
write wc://shutdown
end
close wc://quiet
flush wc://shutdown
close wc://shutdown
