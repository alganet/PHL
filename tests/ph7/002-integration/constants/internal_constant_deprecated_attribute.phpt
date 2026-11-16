--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Deprecated engine constants carry #[Deprecated]
--FILE--
<?php
// php declares its deprecated constants #[\Deprecated(since:, message:)].
set_error_handler(function ($no, $msg) { echo "E$no: $msg\n"; return true; });
foreach (['E_STRICT', 'MT_RAND_PHP', 'FILE_TEXT', 'SUNFUNCS_RET_STRING', 'DATE_RFC7231', 'E_ALL'] as $n) {
    $r = new ReflectionConstant($n);
    foreach ($r->getAttributes() as $a) {
        $d = $a->newInstance();
        echo $n, ': ', $a->getName(), ' target=', $a->getTarget(), ' args=', json_encode($a->getArguments()),
            ' since=', $d->since, ' message=', $d->message, "\n";
    }
    if (!$r->getAttributes()) echo $n, ": none\n";
}
var_dump(count((new ReflectionConstant('E_STRICT'))->getAttributes(Deprecated::class)));
// naming one after reflecting it still says php's notice once
var_dump(E_STRICT);
var_dump(constant('MT_RAND_PHP'));
// a user constant's own #[\Deprecated] still warns
#[\Deprecated('use NEW')]
const OLD = 1;
var_dump(OLD);
var_dump(json_encode(array_map(fn($a) => $a->getArguments(), (new ReflectionConstant('OLD'))->getAttributes())));
--EXPECT--
E_STRICT: Deprecated target=64 args={"since":"8.4","message":"the error level was removed"} since=8.4 message=the error level was removed
MT_RAND_PHP: Deprecated target=64 args={"since":"8.3","message":"as it uses a biased non-standard variant of Mt19937"} since=8.3 message=as it uses a biased non-standard variant of Mt19937
FILE_TEXT: Deprecated target=64 args={"since":"8.1","message":"as the constant has no effect"} since=8.1 message=as the constant has no effect
SUNFUNCS_RET_STRING: Deprecated target=64 args={"since":"8.4","message":"as date_sunrise() and date_sunset() were deprecated in 8.1"} since=8.4 message=as date_sunrise() and date_sunset() were deprecated in 8.1
DATE_RFC7231: Deprecated target=64 args={"since":"8.5","message":"as this format ignores the associated timezone and always uses GMT"} since=8.5 message=as this format ignores the associated timezone and always uses GMT
E_ALL: none
int(1)
E8192: Constant E_STRICT is deprecated since 8.4, the error level was removed
int(2048)
E8192: Constant MT_RAND_PHP is deprecated since 8.3, as it uses a biased non-standard variant of Mt19937
int(1)
E16384: Constant OLD is deprecated, use NEW
int(1)
string(13) "[["use NEW"]]"
