--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv_mime_encode() runs out of room before it meets a character it cannot write
--SKIPIF--
<?php
// The rows are glibc's own tables and grammar, which PHL reproduces on every
// platform; a php over another iconv (libiconv on macOS and Windows) answers
// its library's, so only the oracle is skipped there.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* glibc's converter writes what opens its output -- a marked wide target's
 * mark, ISO-2022-KR's header -- and then wants the target's smallest unit of
 * room before it takes a character at all. So when an encoded word's room is
 * gone, a character the target cannot hold (😀 in UCS-2) is E2BIG first, which
 * php's MIME encoder reports as its own "Unknown error" or "Buffer length
 * exceeded" rather than an illegal character. (php prints errno beside its
 * "Unknown error", whatever the last libc call left there; it is masked.) */
$msg = '';
set_error_handler(function ($no, $str) use (&$msg) { $msg = $str; return true; });
$e = function ($v, $cs, $sc, $ll) use (&$msg) {
    $msg = '';
    $r = iconv_mime_encode('Subject', $v, ['input-charset' => 'UTF-8', 'output-charset' => $cs, 'scheme' => $sc, 'line-length' => $ll]);
    return ($r === false ? 'false' : str_replace("\r\n", '|', $r)) . ($msg !== '' ? ' [' . preg_replace('/\(\d+\)/', '(N)', $msg) . ']' : '');
};
echo $e("x\u{1F600}y", 'UNICODE', 'Q', 20), "\n";
echo $e("\u{1F600}-aZ=", 'UNICODE', 'B', 26), "\n";
echo $e("\u{1F600}\\?_\\Za한中a", 'ISO-2022-KR', 'B', 29), "\n";
echo $e("文\n\u{1F600}", 'ISO-2022-CN', 'Q', 30), "\n";
echo $e("héllo wörld", 'UTF-16', 'B', 40), "\n";
echo $e("中文字符串测试", 'UCS-4BE', 'Q', 76), "\n";
mt_srand(88); $pool = ['a', 'Z', ' ', 'é', '中', "\u{1F600}", 'ｱ', '€', '-', '=', '?', '_', "\t", 'ß', '한', '~', '\\'];
$cl = ['ASCII', 'ISO-8859-1', 'EUC-JP', 'SJIS', 'ISO-2022-JP', 'ISO-2022-KR', 'UTF-7', 'GB18030', 'BIG5', 'EUC-KR', 'ISO-2022-CN', 'BIG5-HKSCS', 'UTF-16', 'UCS-2', 'UTF-32', 'UNICODE'];
$o = '';
for ($n = 0; $n < 1500; $n++) {
    $v = ''; $k = mt_rand(1, 24); for ($j = 0; $j < $k; $j++) $v .= $pool[mt_rand(0, count($pool) - 1)];
    $o .= $e($v, $cl[mt_rand(0, count($cl) - 1)], mt_rand(0, 1) ? 'B' : 'Q', mt_rand(16, 90)) . "\n";
}
echo "fuzz: ", md5($o), "\n";
--EXPECT--
false [iconv_mime_encode(): Unknown error (N)]
false [iconv_mime_encode(): Buffer length exceeded]
false [iconv_mime_encode(): Buffer length exceeded]
false [iconv_mime_encode(): Detected an illegal character in input string]
Subject: =?UTF-16?B?//5oAOkAbAA=?=| =?UTF-16?B?//5sAG8AIAB3APYAcgA=?=| =?UTF-16?B?//5sAGQA?=
Subject: =?UCS-4BE?Q?=00=00N-=00=00e=87=00=00[W=00=00{&=00=00N2=00=00mK?=| =?UCS-4BE?Q?=00=00=8B=D5?=
fuzz: c0e181d23543e89aac05f5c91542be9b
