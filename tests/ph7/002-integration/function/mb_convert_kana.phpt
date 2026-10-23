--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_convert_kana(): every flag letter, the voiced-mark glue of K/H with V, php's refusals of a mode that converts one set both ways, and the conversion read and written in other encodings
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$hex = function ($s) { return bin2hex($s); };
$src = "Ab1 !\"'\\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－";
foreach (['', 'KV', 'K', 'H', 'HV', 'k', 'h', 'c', 'C', 'A', 'a', 'R', 'r', 'N', 'n', 'S', 's', 'M', 'm', 'V', 'KVa', 'HVC', 'ASKV', 'askh', 'Cn', 'cm', 'AA', 'KVSMN'] as $mode) {
    echo str_pad("'$mode'", 8), mb_convert_kana($src, $mode), "\n";
}
echo mb_convert_kana($src), "\n";
echo "-- glue at the edges\n";
foreach (["ｶﾞ", "ｶ", "ﾞ", "ｶﾞﾞ", "ﾞｶ", "ｱﾞ", "ｳﾞ", "ﾊﾟﾟ"] as $s) {
    echo $hex($s), ' KV:', $hex(mb_convert_kana($s, 'KV')), ' HV:', $hex(mb_convert_kana($s, 'HV')), ' K:', $hex(mb_convert_kana($s, 'K')), "\n";
}
echo "-- refusals\n";
foreach (['x', 'Kx', 'Aa', 'AR', 'Ar', 'Rr', 'Nn', 'aN', 'Ss', 'Kk', 'Hh', 'Mm', 'Cc', 'HK', 'hC', 'hc', 'kC', 'kc', 'hk', 'VV'] as $mode) {
    try {
        echo "'", addcslashes($mode, "\0"), "' ", $hex(mb_convert_kana('ア', $mode)), "\n";
    } catch (ValueError $e) {
        echo "'", addcslashes($mode, "\0"), "' ", $e->getMessage(), "\n";
    }
}
try { mb_convert_kana('a', 'K', 'nope'); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
echo "-- encodings\n";
foreach (['SJIS', 'EUC-JP', 'UTF-16', 'UTF-16LE', 'ASCII', 'ISO-8859-1', 'UTF-7', 'UCS-4'] as $enc) {
    $in = mb_convert_encoding("ｶﾞA１あ", $enc, 'UTF-8');
    echo str_pad($enc, 11), $hex(mb_convert_kana($in, 'KVa', $enc)), ' ', $hex(mb_convert_kana($in, 'hA', $enc)), "\n";
}
echo $hex(mb_convert_kana("\xFF\xFE\x71\xFF\x9E\xFF", 'KV', 'UTF-16')), "\n";
echo $hex(mb_convert_kana("a\xFFｶ\xE3\x81", 'KV')), "\n";
echo $hex(mb_convert_kana("", 'KV')), "\n";
try { mb_convert_kana('a', "K\0"); } catch (ValueError $e) { echo bin2hex(substr($e->getMessage(), -12)), "\n"; }
try { mb_convert_kana(); } catch (ArgumentCountError $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
''      Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'KV'    Ab1 !"'\~ アガパヴヲー。「 アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'K'     Ab1 !"'\~ アカ゛ハ゜ウ゛ヲー。「 アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'H'     Ab1 !"'\~ あか゛は゜う゛をー。「 アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'HV'    Ab1 !"'\~ あがぱう゛をー。「 アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'k'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ ｱｶﾞﾊﾟｳﾞ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'h'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ ｱｶﾞﾊﾟ　ＡＢ１！＂＇＼～ ‘’“”￥－
'c'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ あがぱヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'C'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ アガパ　ＡＢ１！＂＇＼～ ‘’“”￥－
'A'     Ａｂ１ ！"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'a'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　AB1!＂＇＼～ ‘’“”￥-
'R'     Ａｂ1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'r'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　AB１！＂＇＼～ ‘’“”￥－
'N'     Ab１ !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'n'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ1！＂＇＼～ ‘’“”￥－
'S'     Ab1　!"'\~　ｱｶﾞﾊﾟｳﾞｦｰ｡｢　アガパヴ　あがぱ　ＡＢ１！＂＇＼～　‘’“”￥－
's'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ ＡＢ１！＂＇＼～ ‘’“”￥－
'M'     Ab1 !”’￥￣ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'm'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇\～ ''""\－
'V'     Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'KVa'   Ab1 !"'\~ アガパヴヲー。「 アガパヴ あがぱ　AB1!＂＇＼～ ‘’“”￥-
'HVC'   Ab1 !"'\~ あがぱう゛をー。「 アガパヴ アガパ　ＡＢ１！＂＇＼～ ‘’“”￥－
'ASKV'  Ａｂ１　！"'\~　アガパヴヲー。「　アガパヴ　あがぱ　ＡＢ１！＂＇＼～　‘’“”￥－
'askh'  Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ ｱｶﾞﾊﾟｳﾞ ｱｶﾞﾊﾟ AB1!＂＇＼～ ‘’“”￥-
'Cn'    Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ アガパ　ＡＢ1！＂＇＼～ ‘’“”￥－
'cm'    Ab1 !"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ あがぱヴ あがぱ　ＡＢ１！＂＇\～ ''""\－
'AA'    Ａｂ１ ！"'\~ ｱｶﾞﾊﾟｳﾞｦｰ｡｢ アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
'KVSMN' Ab１　!”’￥￣　アガパヴヲー。「　アガパヴ　あがぱ　ＡＢ１！＂＇＼～　‘’“”￥－
Ab1 !"'\~ アガパヴヲー。「 アガパヴ あがぱ　ＡＢ１！＂＇＼～ ‘’“”￥－
-- glue at the edges
efbdb6efbe9e KV:e382ac HV:e3818c K:e382abe3829b
efbdb6 KV:e382ab HV:e3818b K:e382ab
efbe9e KV:e3829b HV:e3829b K:e3829b
efbdb6efbe9eefbe9e KV:e382ace3829b HV:e3818ce3829b K:e382abe3829be3829b
efbe9eefbdb6 KV:e3829be382ab HV:e3829be3818b K:e3829be382ab
efbdb1efbe9e KV:e382a2e3829b HV:e38182e3829b K:e382a2e3829b
efbdb3efbe9e KV:e383b4 HV:e38186e3829b K:e382a6e3829b
efbe8aefbe9fefbe9f KV:e38391e3829c HV:e381b1e3829c K:e3838fe3829ce3829c
-- refusals
'x' 'x' mb_convert_kana(): Argument #2 ($mode) contains invalid flag: 'x'
'Kx' 'Kx' mb_convert_kana(): Argument #2 ($mode) contains invalid flag: 'x'
'Aa' 'Aa' mb_convert_kana(): Argument #2 ($mode) must not combine 'A' and 'a' flags
'AR' e382a2
'Ar' 'Ar' mb_convert_kana(): Argument #2 ($mode) must not combine 'A' and 'r' flags
'Rr' 'Rr' mb_convert_kana(): Argument #2 ($mode) must not combine 'R' and 'r' flags
'Nn' 'Nn' mb_convert_kana(): Argument #2 ($mode) must not combine 'N' and 'n' flags
'aN' 'aN' mb_convert_kana(): Argument #2 ($mode) must not combine 'N' and 'a' flags
'Ss' 'Ss' mb_convert_kana(): Argument #2 ($mode) must not combine 'S' and 's' flags
'Kk' 'Kk' mb_convert_kana(): Argument #2 ($mode) must not combine 'K' and 'k' flags
'Hh' 'Hh' mb_convert_kana(): Argument #2 ($mode) must not combine 'H' and 'h' flags
'Mm' 'Mm' mb_convert_kana(): Argument #2 ($mode) must not combine 'M' and 'm' flags
'Cc' 'Cc' mb_convert_kana(): Argument #2 ($mode) must not combine 'C' and 'c' flags
'HK' 'HK' mb_convert_kana(): Argument #2 ($mode) must not combine 'H' and 'K' flags
'hC' 'hC' mb_convert_kana(): Argument #2 ($mode) must not combine 'h' and 'C' flags
'hc' 'hc' mb_convert_kana(): Argument #2 ($mode) must not combine 'h' and 'c' flags
'kC' 'kC' mb_convert_kana(): Argument #2 ($mode) must not combine 'k' and 'C' flags
'kc' 'kc' mb_convert_kana(): Argument #2 ($mode) must not combine 'k' and 'c' flags
'hk' efbdb1
'VV' e382a2
mb_convert_kana(): Argument #3 ($encoding) must be a valid encoding, "nope" given
-- encodings
SJIS       834b413182a0 b6de82608250b1
EUC-JP     a5ac4131a4a2 8eb68edea3c1a3b18eb1
UTF-16     30ac004100313042 ff76ff9eff21ff11ff71
UTF-16LE   ac30410031004230 76ff9eff21ff11ff71ff
ASCII      3f3f413f3f 3f3f3f3f3f
ISO-8859-1 3f3f413f3f 3f3f3f3f3f
UTF-7      2b4d4b772d41312b4d45492d 2b2f33622f6e7638682f78482f63512d
UCS-4      000030ac000000410000003100003042 0000ff760000ff9e0000ff210000ff110000ff71
30a2309b
613fe382ab3f

616c696420666c61673a2027
mb_convert_kana() expects at least 1 argument, 0 given
