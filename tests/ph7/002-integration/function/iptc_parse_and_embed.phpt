--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
iptcparse() reads IPTC records and iptcembed() writes them into a JPEG's APP13 block
--FILE--
<?php
// iptcparse() reads IPTC records (0x1C, dataset, record, length) into
// "dataset#record" lists; iptcembed() writes a Photoshop APP13 block into a JPEG
// at its first APP0/APP1, replacing an APP13 already there.
set_error_handler(function ($no, $msg) use (&$d) {
    if (!(error_reporting() & $no)) return true;
    echo "W: ", str_replace($d, 'D', $msg), "\n";
    return true;
});
$rec = fn($ds, $rn, $data) => "\x1C" . chr($ds) . chr($rn) . pack('n', strlen($data)) . $data;
$long = fn($ds, $rn, $data) => "\x1C" . chr($ds) . chr($rn) . "\x80\x04" . pack('N', strlen($data)) . $data;
$iptc = $rec(2, 5, 'Title') . $rec(2, 25, 'one') . $rec(2, 25, 'two') . $rec(1, 90, "\x1B%G");
$parse = [
    'records' => $iptc,
    'junk before' => "xx\x1Cy" . $iptc,
    'long tag' => $long(2, 120, str_repeat('L', 300)),
    'truncated' => substr($iptc, 0, 12),
    'record 3 is not a start' => "\x1C\x03\x05\x00\x01A",
    'stops at non-IPTC' => $rec(2, 5, 'A') . "Z" . $rec(2, 6, 'B'),
    'empty' => '',
    'nothing' => 'hello',
    'header only' => "\x1C\x02\x05\x00",
];
foreach ($parse as $label => $s) {
    echo "parse $label: ", json_encode(iptcparse($s)), "\n";
}
$d = sys_get_temp_dir() . '/phl_iptc_' . getmypid();
@mkdir($d);
$seg = fn($m, $payload) => "\xFF" . chr($m) . pack('n', strlen($payload) + 2) . $payload;
$jfif = "\xFF\xD8" . $seg(0xE0, "JFIF\0\x01\x01\0\0\x01\0\x01\0\0") . $seg(0xDB, str_repeat("\x01", 5))
    . "\xFF\xDA" . pack('n', 4) . "\x01\x02" . "scan\xFF\x00data" . "\xFF\xD9";
$withApp13 = "\xFF\xD8" . $seg(0xE0, "JFIF\0") . $seg(0xED, "Photoshop 3.0\0old") . $seg(0xDB, "q") . "\xFF\xDA\x00\x02xx\xFF\xD9";
$exifFirst = "\xFF\xD8" . $seg(0xE1, "Exif\0\0abc") . $seg(0xE0, "JFIF\0") . "\xFF\xDA\x00\x02yy\xFF\xD9";
$padded = "\xFF\xD8\xFF\xFF\xFF\xE0\x00\x04ab\xFF\xDA\x00\x02z";
$files = ['jfif' => $jfif, 'with app13' => $withApp13, 'exif first' => $exifFirst, 'padded marker' => $padded,
    'not a jpeg' => "GIF89a", 'no soi' => "\xFF\xE0", 'empty' => ''];
foreach ($files as $label => $bytes) {
    file_put_contents("$d/img", $bytes);
    $r = iptcembed($iptc, "$d/img");
    echo "embed $label: ", $r === false ? 'false' : bin2hex($r), "\n";
    if (is_string($r)) echo "  reparsed: ", json_encode(iptcparse($r)), "\n";
}
file_put_contents("$d/img", $jfif);
echo "odd length: ", bin2hex(iptcembed('abc', "$d/img")), "\n";
ob_start(); $r = iptcembed('ab', "$d/img", 1); $out = ob_get_clean();
echo "spool 1: ", bin2hex($out) === bin2hex($r) ? 'echoed and returned' : 'differs', " ", strlen($out), "\n";
ob_start(); $r = iptcembed('ab', "$d/img", 2); $out = ob_get_clean();
echo "spool 2: ", var_export($r, true), " ", bin2hex($out), "\n";
var_dump(iptcembed('ab', "$d/none"));
try { iptcembed('ab', "a\0b"); } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
unlink("$d/img"); rmdir($d);
echo new ReflectionFunction('iptcparse'), new ReflectionFunction('iptcembed');
--EXPECT--
parse records: {"2#005":["Title"],"2#025":["one","two"],"1#090":["\u001b%G"]}
parse junk before: {"2#005":["Title"],"2#025":["one","two"],"1#090":["\u001b%G"]}
parse long tag: {"2#120":["LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL"]}
parse truncated: {"2#005":["Title"]}
parse record 3 is not a start: false
parse stops at non-IPTC: {"2#005":["A"]}
parse empty: false
parse nothing: false
parse header only: false
embed jfif: ffd8ffe000104a46494600010100000100010000ffed003e50686f746f73686f7020332e30003842494d04040000000000221c020500055469746c651c021900036f6e651c0219000374776f1c015a00031b2547ffdb00070101010101ffda000401027363616eff0064617461ffd9
  reparsed: {"2#005":["Title"],"2#025":["one","two"],"1#090":["\u001b%G"]}
embed with app13: ffd8ffe000074a46494600ffed003e50686f746f73686f7020332e30003842494d04040000000000221c020500055469746c651c021900036f6e651c0219000374776f1c015a00031b2547ffdb000371ffda00027878ffd9
  reparsed: {"2#005":["Title"],"2#025":["one","two"],"1#090":["\u001b%G"]}
embed exif first: ffd8ffe1000b457869660000616263ffed003e50686f746f73686f7020332e30003842494d04040000000000221c020500055469746c651c021900036f6e651c0219000374776f1c015a00031b2547ffe000074a46494600ffda00027979ffd9
  reparsed: {"2#005":["Title"],"2#025":["one","two"],"1#090":["\u001b%G"]}
embed padded marker: ffd8ffffffe000046162ffed003e50686f746f73686f7020332e30003842494d04040000000000221c020500055469746c651c021900036f6e651c0219000374776f1c015a00031b2547ffda00027a
  reparsed: {"2#005":["Title"],"2#025":["one","two"],"1#090":["\u001b%G"]}
embed not a jpeg: false
embed no soi: false
embed empty: false
odd length: ffd8ffe000104a46494600010100000100010000ffed002050686f746f73686f7020332e30003842494d040400000000000461626300ffdb00070101010101ffda000401027363616eff0064617461ffd9
spool 1: echoed and returned 79
spool 2: true ffd8ffe000104a46494600010100000100010000ffed001e50686f746f73686f7020332e30003842494d04040000000000026162ffdb00070101010101ffda000401027363616eff0064617461ffd9
W: iptcembed(): Unable to open D/none
bool(false)
ValueError: iptcembed(): Argument #2 ($filename) must not contain any null bytes
Function [ <internal:standard> function iptcparse ] {

  - Parameters [1] {
    Parameter #0 [ <required> string $iptc_block ]
  }
  - Return [ array|false ]
}
Function [ <internal:standard> function iptcembed ] {

  - Parameters [3] {
    Parameter #0 [ <required> string $iptc_data ]
    Parameter #1 [ <required> string $filename ]
    Parameter #2 [ <optional> int $spool = 0 ]
  }
  - Return [ string|bool ]
}
