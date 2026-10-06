--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook's hidden method answers no method-name door
--FILE--
<?php
// A property hook is reported on its PROPERTY: no door that answers a method
// name may see the method the engine compiles the hook into.
class A {
    public int $p { get => 1; set { } }
    public $q { get { return 2; } }
    public function m() {}
}
class B extends A {}
class C {
    public $r { get => 3; }
    public function __call($n, $a) {}
}
$hidden = 'phl_hook_get_p';
$hidden = '__' . $hidden;
var_dump(get_class_methods('A'), get_class_methods(new B));
var_dump(method_exists('A', $hidden), method_exists(new B, strtoupper($hidden)));
var_dump(is_callable([new B, $hidden]), is_callable("A::$hidden"));
var_dump(is_callable([new C, '__phl_hook_get_r']));
try { call_user_func([new B, $hidden]); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
try { Closure::fromCallable([new B, $hidden]); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
$rc = new ReflectionClass('B');
var_dump($rc->hasMethod($hidden));
try { $rc->getMethod($hidden); } catch (ReflectionException $e) { echo $e->getMessage(), "\n"; }
try { new ReflectionMethod('A', $hidden); } catch (ReflectionException $e) { echo $e->getMessage(), "\n"; }
try { ReflectionMethod::createFromMethodName("A::$hidden"); } catch (ReflectionException $e) { echo $e->getMessage(), "\n"; }
// The hook itself still reflects and runs.
$hook = (new ReflectionProperty('B', 'p'))->getHook(PropertyHookType::Get);
var_dump($hook->class, $hook->invoke(new B));
var_dump(count((new ReflectionProperty('A', 'q'))->getHooks()));
--EXPECT--
array(1) {
  [0]=>
  string(1) "m"
}
array(1) {
  [0]=>
  string(1) "m"
}
bool(false)
bool(false)
bool(false)
bool(false)
bool(true)
call_user_func(): Argument #1 ($callback) must be a valid callback, class B does not have a method "__phl_hook_get_p"
Failed to create closure from callable: class B does not have a method "__phl_hook_get_p"
bool(false)
Method B::__phl_hook_get_p() does not exist
Method A::__phl_hook_get_p() does not exist
Method A::__phl_hook_get_p() does not exist
string(1) "A"
int(1)
int(1)
