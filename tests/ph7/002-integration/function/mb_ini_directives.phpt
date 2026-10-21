--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring.* directives: the deprecated encoding ones latch, detect_order and language are checked
--SKIPIF--
<?php if (!function_exists('mb_http_input')) die('skip mbstring'); ?>
--FILE--
<?php
// ext/mbstring's directives: the three old encoding ones are deprecated but
// still latch what they name (empty unlatches); detect_order and language are
// checked; substitute_character switches the substitute at once.
error_reporting(-1);
set_error_handler(function ($no, $msg) { echo "  [$no] $msg\n"; return true; });
$t = function ($label, $f) { echo "$label: "; try { echo json_encode($f()), "\n"; } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; } };
$t('ini internal', fn() => [ini_set('mbstring.internal_encoding', 'ISO-8859-1'), mb_internal_encoding(), ini_get('mbstring.internal_encoding')]);
$t('then default_charset', fn() => [ini_set('default_charset', 'EUC-JP'), mb_internal_encoding()]);
$t('bad internal', fn() => [ini_set('mbstring.internal_encoding', 'nope'), mb_internal_encoding()]);
$t('empty internal', fn() => [ini_set('mbstring.internal_encoding', ''), mb_internal_encoding()]);
ini_set('default_charset', 'UTF-8');
$t('http_output', fn() => [ini_set('mbstring.http_output', 'ISO-8859-1'), mb_http_output()]);
$t('bad http_output', fn() => [ini_set('mbstring.http_output', 'nope'), mb_http_output()]);
$t('http_input', fn() => [ini_set('mbstring.http_input', 'UTF-8,ISO-8859-1'), mb_http_input('I')]);
$t('bad http_input', fn() => [ini_set('mbstring.http_input', 'nope'), mb_http_input('I')]);
$t('empty http_input', fn() => [ini_set('mbstring.http_input', ''), mb_http_input('I')]);
$t('detect_order', fn() => [ini_set('mbstring.detect_order', 'UTF-8, ISO-8859-1'), mb_detect_order()]);
$t('bad detect_order', fn() => [ini_set('mbstring.detect_order', 'UTF-8,nope'), mb_detect_order()]);
$t('auto detect_order', fn() => [ini_set('mbstring.detect_order', 'auto'), mb_detect_order()]);
$t('empty detect_order', fn() => [ini_set('mbstring.detect_order', ''), mb_detect_order()]);
foreach (['none', 'long', 'entity', '63', '0x2A', 'X', '1114112', ''] as $v) $t("subst $v", fn() => [ini_set('mbstring.substitute_character', $v), mb_substitute_character(), ini_get('mbstring.substitute_character')]);
$t('strict', fn() => [ini_set('mbstring.strict_detection', '1'), ini_get('mbstring.strict_detection')]);
$t('language', fn() => [ini_set('mbstring.language', 'English'), ini_get('mbstring.language')]);
$t('bad language', fn() => [ini_set('mbstring.language', 'nope'), ini_get('mbstring.language')]);
$t('encoding_translation', fn() => ini_set('mbstring.encoding_translation', '1'));
$t('regex limits', fn() => [ini_set('mbstring.regex_retry_limit', '5'), ini_get('mbstring.regex_stack_limit')]);
$t('conv', fn() => [ini_set('mbstring.http_output_conv_mimetypes', 'x'), ini_get('mbstring.http_output_conv_mimetypes')]);
--EXPECT--
ini internal:   [8192] ini_set(): Use of mbstring.internal_encoding is deprecated
["","ISO-8859-1","ISO-8859-1"]
then default_charset: ["UTF-8","ISO-8859-1"]
bad internal:   [8192] ini_set(): Use of mbstring.internal_encoding is deprecated
  [2] ini_set(): Unknown encoding "nope" in ini setting
["ISO-8859-1","UTF-8"]
empty internal:   [8192] ini_set(): Use of mbstring.internal_encoding is deprecated
["nope","EUC-JP"]
http_output:   [8192] ini_set(): Use of mbstring.http_output is deprecated
["","ISO-8859-1"]
bad http_output:   [8192] ini_set(): Use of mbstring.http_output is deprecated
[false,"ISO-8859-1"]
http_input:   [8192] ini_set(): Use of mbstring.http_input is deprecated
["",["UTF-8","ISO-8859-1"]]
bad http_input:   [8192] ini_set(): Use of mbstring.http_input is deprecated
  [2] ini_set(): INI setting contains invalid encoding "nope"
[false,["UTF-8","ISO-8859-1"]]
empty http_input:   [8192] ini_set(): Use of mbstring.http_input is deprecated
["UTF-8,ISO-8859-1",["UTF-8"]]
detect_order: ["",["ASCII","UTF-8"]]
bad detect_order:   [2] ini_set(): INI setting contains invalid encoding "nope"
[false,["ASCII","UTF-8"]]
auto detect_order: ["UTF-8, ISO-8859-1",["ASCII","UTF-8"]]
empty detect_order: [false,["ASCII","UTF-8"]]
subst none: ["","none","none"]
subst long: ["none","long","long"]
subst entity: ["long","entity","entity"]
subst 63: ["entity",63,"63"]
subst 0x2A: ["63",42,"0x2A"]
subst X: ["0x2A",42,"X"]
subst 1114112: ["X",1114112,"1114112"]
subst : ["1114112",1114112,""]
strict: ["0","1"]
language: ["neutral","English"]
bad language: [false,"English"]
encoding_translation: false
regex limits: ["1000000","100000"]
conv: ["^(text\/|application\/xhtml\\+xml)","x"]
