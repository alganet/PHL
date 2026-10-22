--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring.* directives: detect_order and language are checked, substitute_character switches at once
--SKIPIF--
<?php if (!function_exists('mb_http_input')) die('skip mbstring'); ?>
--FILE--
<?php
// ext/mbstring's directives: detect_order and language are checked (a run's
// detect order is set at startup only); substitute_character switches the
// substitute at once; the rest are plain values with php's defaults.
error_reporting(-1);
set_error_handler(function ($no, $msg) { echo "  [$no] $msg\n"; return true; });
$t = function ($label, $f) { echo "$label: "; try { echo json_encode($f()), "\n"; } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; } };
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
