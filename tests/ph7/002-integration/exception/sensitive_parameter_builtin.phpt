--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php's own sensitive parameters are boxed in a trace and reflected as #[\SensitiveParameter]
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
function frame(Throwable $e) {
    $f = $e->getTrace()[0];
    echo get_class($e), ' ', preg_replace('/\{closure:.*\}/', '{closure}', $f['function']), '(', implode(', ', array_map(fn($a) => is_object($a) ? get_class($a) : var_export($a, true), $f['args'] ?? [])), ")\n";
}
try { password_hash([], PASSWORD_DEFAULT); } catch (TypeError $e) { frame($e); }
try { password_verify("pw", []); } catch (TypeError $e) { frame($e); }
try { hash_hmac("sha256", "data", []); } catch (TypeError $e) { frame($e); }
try { hash_equals(1, "x"); } catch (TypeError $e) { frame($e); }
try { crypt([]); } catch (Error $e) { frame($e); }
try { hash_pbkdf2("nope", "pw", "salt", 1); } catch (ValueError $e) { frame($e); }
try { array_map(fn($x) => throw new Exception, [1]); } catch (Exception $e) { frame($e); }
foreach (['password_hash', 'password_verify', 'hash_hmac', 'hash_equals', 'strlen'] as $fn) {
    foreach ((new ReflectionFunction($fn))->getParameters() as $p) {
        $a = $p->getAttributes();
        if ($a) {
            echo "$fn \${$p->getName()}: ", $a[0]->getName(), ' target=', $a[0]->getTarget(), ' args=', count($a[0]->getArguments()),
                ' ', get_class($a[0]->newInstance()), ' repeated=', var_export($a[0]->isRepeated(), true), "\n";
        }
    }
}
var_dump(count((new ReflectionParameter('hash_hmac', 2))->getAttributes(SensitiveParameter::class)));
var_dump(count((new ReflectionParameter('hash_hmac', 2))->getAttributes(Attribute::class)));
--EXPECT--
TypeError password_hash(SensitiveParameterValue, '2y')
TypeError password_verify(SensitiveParameterValue, array (
))
TypeError hash_hmac('sha256', 'data', SensitiveParameterValue)
TypeError hash_equals(SensitiveParameterValue, SensitiveParameterValue)
ArgumentCountError crypt(SensitiveParameterValue)
ValueError hash_pbkdf2('nope', SensitiveParameterValue, 'salt', 1)
Exception {closure}(1)
password_hash $password: SensitiveParameter target=32 args=0 SensitiveParameter repeated=false
password_verify $password: SensitiveParameter target=32 args=0 SensitiveParameter repeated=false
hash_hmac $key: SensitiveParameter target=32 args=0 SensitiveParameter repeated=false
hash_equals $known_string: SensitiveParameter target=32 args=0 SensitiveParameter repeated=false
hash_equals $user_string: SensitiveParameter target=32 args=0 SensitiveParameter repeated=false
int(1)
int(0)
