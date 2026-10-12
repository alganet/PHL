--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a damaged phar-format archive is refused in php's words
--DESCRIPTION--
php's phar-format reader takes ` ?>` or `\n?>` after the halt token, then
`\r\n` or `\n` (a `\r` alone is refused), then the manifest's length, its
header, its entry count and api, and -- before anything else in the manifest
-- the signature: its `GBMB` frame, its kind, its digest. A tampered manifest
therefore fails as a signature, and an archive cut short fails on its frame.
Without a signature php refuses the archive while phar.require_hash is on.
Every refusal is a whole sentence naming the file.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharfmt-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
$p = new Phar("$d/src.phar"); $p->setStub('<?php __HALT_COMPILER(); ?>'); $p['a.txt'] = str_repeat('x', 50); $p['b.txt'] = 'yy'; unset($p);
$b = file_get_contents("$d/src.phar");
$h = stripos($b, '__HALT_COMPILER();') + 18;
$m = $h + 5;
$mlen = unpack('V', substr($b, $m, 4))[1];
$hdr = $m + 4;
function sig($body) { $hash = hash('sha256', $body, true); return $body . $hash . pack('V', 3) . 'GBMB'; }
$manifestEnd = $hdr + $mlen;
$cases = [
  'ok' => $b,
  'cut-tail' => substr($b, 0, strlen($b) - 30),
  'stub-end-short' => substr($b, 0, $h + 2),
  'stub-cr-no-lf' => substr_replace($b, "\r?", $h + 3, 2),
  'no-space' => substr_replace($b, "?>\r\n", $h, 5),
  'manifest-len-short' => substr($b, 0, $m + 2),
  'manifest-huge' => substr_replace($b, pack('V', 200 * 1048576), $m, 4),
  'manifest-tiny' => substr_replace($b, pack('V', 10), $m, 4),
  'zero-entries' => substr_replace($b, pack('V', 0), $hdr, 4),
  'api-old' => substr_replace($b, "\x09\x00", $hdr + 4, 2),
  'no-sig-flag' => substr_replace($b, pack('V', 0), $hdr + 6, 4),
  'no-gbmb' => substr($b, 0, -4) . 'XXXX',
  'sig-type-9' => substr_replace($b, pack('V', 9), strlen($b) - 8, 4),
  'too-many' => substr_replace($b, pack('V', 99), $hdr, 4),
  'zero-name' => substr_replace($b, pack('V', 0), $hdr + 18 + 4, 4),
];
foreach ($cases as $k => $data) {
  file_put_contents("$d/$k.phar", $data);
  echo "$k: ";
  try { $t = new Phar("$d/$k.phar"); echo "ok ", count($t), "\n"; unset($t); }
  catch (Throwable $e) { echo get_class($e), ": ", rel($e->getMessage()), "\n"; }
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
ok: ok 2
cut-tail: UnexpectedValueException: phar "D/cut-tail.phar" has a broken signature
stub-end-short: UnexpectedValueException: internal corruption of phar "D/stub-end-short.phar" (truncated manifest at stub end)
stub-cr-no-lf: UnexpectedValueException: internal corruption of phar "D/stub-cr-no-lf.phar" (truncated manifest at stub end)
no-space: UnexpectedValueException: manifest cannot be larger than 100 MB in phar "D/no-space.phar"
manifest-len-short: UnexpectedValueException: internal corruption of phar "D/manifest-len-short.phar" (truncated manifest at manifest length)
manifest-huge: UnexpectedValueException: manifest cannot be larger than 100 MB in phar "D/manifest-huge.phar"
manifest-tiny: UnexpectedValueException: internal corruption of phar "D/manifest-tiny.phar" (truncated manifest header)
zero-entries: UnexpectedValueException: in phar "D/zero-entries.phar", manifest claims to have zero entries.  Phars must have at least 1 entry
api-old: UnexpectedValueException: phar "D/api-old.phar" is API version 0.9.0, and cannot be processed
no-sig-flag: UnexpectedValueException: phar "D/no-sig-flag.phar" does not have a signature
no-gbmb: UnexpectedValueException: phar "D/no-gbmb.phar" has a broken signature
sig-type-9: UnexpectedValueException: phar "D/sig-type-9.phar" has a broken or unsupported signature
too-many: UnexpectedValueException: phar "D/too-many.phar" SHA256 signature could not be verified: broken signature
zero-name: UnexpectedValueException: phar "D/zero-name.phar" SHA256 signature could not be verified: broken signature
