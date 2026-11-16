--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Deprecated internal functions and methods carry #[Deprecated]
--FILE--
<?php
// php declares its deprecated functions and methods #[\Deprecated(since:, message:)].
function show(array $attrs) {
    foreach ($attrs as $a) {
        $d = $a->newInstance();
        echo '  ', $a->getName(), ' target=', $a->getTarget(), ' repeated=', var_export($a->isRepeated(), true),
            ' args=', json_encode($a->getArguments()), ' since=', var_export($d->since, true),
            ' message=', var_export($d->message, true), "\n";
    }
}
echo "date_sunrise:\n"; show((new ReflectionFunction('date_sunrise'))->getAttributes());
echo "zip_entry_open:\n"; show((new ReflectionFunction('zip_entry_open'))->getAttributes());
echo "filtered:\n"; show((new ReflectionFunction('curl_close'))->getAttributes(Deprecated::class));
var_dump(count((new ReflectionFunction('curl_close'))->getAttributes('Other')));
echo "SplObjectStorage::attach:\n"; show((new ReflectionMethod('SplObjectStorage', 'attach'))->getAttributes());
class Store extends SplObjectStorage {}
echo "Store::detach:\n"; show((new ReflectionMethod('Store', 'detach'))->getAttributes());
echo "SplFileInfo::_bad_state_ex:\n"; show((new ReflectionMethod('SplFileInfo', '_bad_state_ex'))->getAttributes());
echo "closure over date_sunset:\n"; show((new ReflectionFunction(Closure::fromCallable('date_sunset')))->getAttributes());
echo "not deprecated:\n"; show((new ReflectionFunction('strlen'))->getAttributes());
// the call still says php's notice
set_error_handler(function ($no, $msg) { echo "E$no: $msg\n"; return true; });
(new SplObjectStorage)->attach(new stdClass);
date_sunrise(0);
--EXPECT--
date_sunrise:
  Deprecated target=2 repeated=false args={"since":"8.1","message":"use date_sun_info() instead"} since='8.1' message='use date_sun_info() instead'
zip_entry_open:
  Deprecated target=2 repeated=false args={"since":"8.0"} since='8.0' message=NULL
filtered:
  Deprecated target=2 repeated=false args={"since":"8.5","message":"as it has no effect since PHP 8.0"} since='8.5' message='as it has no effect since PHP 8.0'
int(0)
SplObjectStorage::attach:
  Deprecated target=4 repeated=false args={"since":"8.5","message":"use method SplObjectStorage::offsetSet() instead"} since='8.5' message='use method SplObjectStorage::offsetSet() instead'
Store::detach:
  Deprecated target=4 repeated=false args={"since":"8.5","message":"use method SplObjectStorage::offsetUnset() instead"} since='8.5' message='use method SplObjectStorage::offsetUnset() instead'
SplFileInfo::_bad_state_ex:
  Deprecated target=4 repeated=false args={"since":"8.2"} since='8.2' message=NULL
closure over date_sunset:
  Deprecated target=2 repeated=false args={"since":"8.1","message":"use date_sun_info() instead"} since='8.1' message='use date_sun_info() instead'
not deprecated:
E8192: Method SplObjectStorage::attach() is deprecated since 8.5, use method SplObjectStorage::offsetSet() instead
E8192: Function date_sunrise() is deprecated since 8.1, use date_sun_info() instead
