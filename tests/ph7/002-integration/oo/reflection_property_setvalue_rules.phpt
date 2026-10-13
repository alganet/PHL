--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionProperty::setValue() writes as php's zend_update_property does
--DESCRIPTION--
setValue() counts its own arguments: exactly (object, value) for an instance
property, (ignored, value) for a static one -- whose one-argument form is
deprecated -- and "expects exactly 2 arguments" for any other count. The write
is the object's own property write, run with the class the reflector was built
for as the scope -- so private(set) and protected(set) are writable from where
they were declared, and refused through a subclass's reflector -- and, being
an internal call, in weak mode whatever the caller's strict_types says. An
object of another class gets its own write of that name. getValue(),
getRawValue() and isInitialized() refuse an object that is no instance of the
declaring class.
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
declare(strict_types=1);
class RpsC { public private(set) int $a = 1; public protected(set) int $b = 2; public int $c = 3;
    public readonly int $r; public static int $s = 5; }
class RpsSub extends RpsC {}
class RpsD {}
class RpsE { public int $c = 0; }
#[AllowDynamicProperties] class RpsDyn {}
function t($label, $fn) {
    try {
        $r = var_export($fn(), true);
        echo "$label: $r\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ': ', $e->getMessage(), "\n";
    }
}
$o = new RpsC;
t('private(set)', function () use ($o) { (new ReflectionProperty(RpsC::class, 'a'))->setValue($o, 10); return $o->a; });
t('protected(set)', function () use ($o) { (new ReflectionProperty(RpsC::class, 'b'))->setValue($o, 20); return $o->b; });
t('private(set) through the subclass', function () { $s = new RpsSub; (new ReflectionProperty(RpsSub::class, 'a'))->setValue($s, 11); return $s->a; });
t('protected(set) through the subclass', function () { $s = new RpsSub; (new ReflectionProperty(RpsSub::class, 'b'))->setValue($s, 21); return $s->b; });
t('weak "7"', function () use ($o) { (new ReflectionProperty(RpsC::class, 'c'))->setValue($o, "7"); return $o->c; });
t('weak "x"', function () use ($o) { (new ReflectionProperty(RpsC::class, 'c'))->setValue($o, "x"); return $o->c; });
t('readonly, first write', function () use ($o) { (new ReflectionProperty(RpsC::class, 'r'))->setValue($o, 9); return $o->r; });
t('readonly, again', function () use ($o) { (new ReflectionProperty(RpsC::class, 'r'))->setValue($o, 8); return $o->r; });
t('one argument', function () use ($o) { (new ReflectionProperty(RpsC::class, 'c'))->setValue($o); return $o->c; });
t('none', function () { (new ReflectionProperty(RpsC::class, 'c'))->setValue(); return 1; });
t('three', function () use ($o) { (new ReflectionProperty(RpsC::class, 'c'))->setValue($o, 1, 2); return 1; });
t('null object', function () { (new ReflectionProperty(RpsC::class, 'c'))->setValue(null, 1); return 1; });
t('string object', function () { (new ReflectionProperty(RpsC::class, 'c'))->setValue("x", 1); return 1; });
t('static, one argument', function () { (new ReflectionProperty(RpsC::class, 's'))->setValue(50); return RpsC::$s; });
t('static, two', function () { (new ReflectionProperty(RpsC::class, 's'))->setValue(null, "51"); return RpsC::$s; });
t('static, none', function () { (new ReflectionProperty(RpsC::class, 's'))->setValue(); return RpsC::$s; });
t('another class with that property', function () { $e = new RpsE; (new ReflectionProperty(RpsC::class, 'c'))->setValue($e, "6"); return $e; });
t('another class taking dynamic ones', function () { $d = new RpsDyn; (new ReflectionProperty(RpsC::class, 'c'))->setValue($d, "1"); return $d; });
t('getValue, another class', function () { return (new ReflectionProperty(RpsC::class, 'c'))->getValue(new RpsD); });
t('getRawValue, another class', function () { return (new ReflectionProperty(RpsC::class, 'c'))->getRawValue(new RpsD); });
t('isInitialized, another class', function () { return (new ReflectionProperty(RpsC::class, 'c'))->isInitialized(new RpsD); });
t('getValue, the parent through the subclass', function () { return (new ReflectionProperty(RpsSub::class, 'c'))->getValue(new RpsC); });
?>
--EXPECTF--
private(set): 10
protected(set): 20
private(set) through the subclass: Error: Cannot modify private(set) property RpsC::$a from scope RpsSub
protected(set) through the subclass: 21
weak "7": 7
weak "x": TypeError: Cannot assign string to property RpsC::$c of type int
readonly, first write: 9
readonly, again: Error: Cannot modify readonly property RpsC::$r
one argument: ArgumentCountError: ReflectionProperty::setValue() expects exactly 2 arguments, 1 given
none: ArgumentCountError: ReflectionProperty::setValue() expects exactly 2 arguments, 0 given
three: ArgumentCountError: ReflectionProperty::setValue() expects exactly 2 arguments, 3 given
null object: TypeError: ReflectionProperty::setValue(): Argument #1 ($objectOrValue) must be of type object, null given
string object: TypeError: ReflectionProperty::setValue(): Argument #1 ($objectOrValue) must be of type object, string given

Deprecated: Calling ReflectionProperty::setValue() with a single argument is deprecated in %s on line 31
static, one argument: 50
static, two: 51
static, none: ArgumentCountError: ReflectionProperty::setValue() expects exactly 2 arguments, 0 given
another class with that property: \RpsE::__set_state(array(
   'c' => 6,
))
another class taking dynamic ones: \RpsDyn::__set_state(array(
   'c' => '1',
))
getValue, another class: ReflectionException: Given object is not an instance of the class this property was declared in
getRawValue, another class: ReflectionException: Given object is not an instance of the class this property was declared in
isInitialized, another class: ReflectionException: Given object is not an instance of the class this property was declared in
getValue, the parent through the subclass: 3
