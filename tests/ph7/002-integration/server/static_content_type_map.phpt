--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a static file is typed from php's whole extension map
--DESCRIPTION--
A sample across php's CLI server map (jshttp/mime-db 1.52.0 reduced by the
mime-types precedence): every twentieth extension and a set real sites serve.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvmime_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
$exts = explode(' ', '123 aep asc azw btif cbt cgm cmx csv def docx dxf eps f77 flv g3w gnumeric h hps igl its jpg jxss kwd ltf ma mdx mkd mp4s mscml mxl nq odm osfpvg p7m pem pm prf qwt ris rsd sdc sgi skm spf stk swi teicorpus trig udeb uvm uvx vsd wdb wmx x3dvz xer xm xwd zmm mjs wasm webp avif md yaml xhtml mp4 webm svgz 7z jsm ics vtt otf apng json map');
$files = [];
foreach ($exts as $e) {
    $files[] = $f = "f.$e";
    file_put_contents("$tmpdir/$f", "x\n");
}
$port = phpt_free_port(21850, 50);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
foreach ($files as $f) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "HEAD /$f HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    $head = substr($out, 0, (int) strpos($out, "\r\n\r\n"));
    echo "$f ", preg_match('/^Content-Type: (.*)$/mi', $head, $m) ? trim($m[1]) : '-', "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach ($files as $f) {
    unlink("$tmpdir/$f");
}
rmdir($tmpdir);
?>
--EXPECT--
f.123 application/vnd.lotus-1-2-3
f.aep application/vnd.audiograph
f.asc application/pgp-keys
f.azw application/vnd.amazon.ebook
f.btif image/prs.btif
f.cbt application/x-cbr
f.cgm image/cgm
f.cmx image/x-cmx
f.csv text/csv; charset=UTF-8
f.def text/plain; charset=UTF-8
f.docx application/vnd.openxmlformats-officedocument.wordprocessingml.document
f.dxf image/vnd.dxf
f.eps application/postscript
f.f77 text/x-fortran; charset=UTF-8
f.flv video/x-flv
f.g3w application/vnd.geospace
f.gnumeric application/x-gnumeric
f.h text/x-c; charset=UTF-8
f.hps application/vnd.hp-hps
f.igl application/vnd.igloader
f.its application/its+xml
f.jpg image/jpeg
f.jxss image/jxss
f.kwd application/vnd.kde.kword
f.ltf application/vnd.frogans.ltf
f.ma application/mathematica
f.mdx text/mdx; charset=UTF-8
f.mkd text/x-markdown; charset=UTF-8
f.mp4s application/mp4
f.mscml application/mediaservercontrol+xml
f.mxl application/vnd.recordare.musicxml
f.nq application/n-quads
f.odm application/vnd.oasis.opendocument.text-master
f.osfpvg application/vnd.yamaha.openscoreformat.osfpvg+xml
f.p7m application/pkcs7-mime
f.pem application/x-x509-ca-cert
f.pm application/x-perl
f.prf application/pics-rules
f.qwt application/vnd.quark.quarkxpress
f.ris application/x-research-info-systems
f.rsd application/rsd+xml
f.sdc application/vnd.stardivision.calc
f.sgi image/sgi
f.skm application/vnd.koan
f.spf application/vnd.yamaha.smaf-phrase
f.stk application/hyperstudio
f.swi application/vnd.aristanetworks.swi
f.teicorpus application/tei+xml
f.trig application/trig
f.udeb application/x-debian-package
f.uvm video/vnd.dece.mobile
f.uvx application/vnd.dece.unspecified
f.vsd application/vnd.visio
f.wdb application/vnd.ms-works
f.wmx video/x-ms-wmx
f.x3dvz model/x3d+vrml
f.xer application/patch-ops-error+xml
f.xm audio/xm
f.xwd image/x-xwindowdump
f.zmm application/vnd.handheld-entertainment+xml
f.mjs application/javascript
f.wasm application/wasm
f.webp image/webp
f.avif image/avif
f.md text/markdown; charset=UTF-8
f.yaml text/yaml; charset=UTF-8
f.xhtml application/xhtml+xml
f.mp4 video/mp4
f.webm video/webm
f.svgz image/svg+xml
f.7z application/x-7z-compressed
f.jsm application/javascript
f.ics text/calendar; charset=UTF-8
f.vtt text/vtt; charset=UTF-8
f.otf font/otf
f.apng image/apng
f.json application/json
f.map application/json
