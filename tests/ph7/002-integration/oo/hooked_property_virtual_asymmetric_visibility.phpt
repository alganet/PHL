--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A virtual property with only one hook refuses a set visibility
--DESCRIPTION--
A virtual hooked property that only reads (or only writes) has nothing for
private(set)/protected(set) to restrict, so php refuses one, naming the
operation the property has. It is asked where the virtual-default refusal is:
at the end of the last hook in a class with no parent, blamed on that hook's
last line, and at the class link in one with a parent, blamed on the class
line -- where a hook inherited from a virtual parent counts, and a backed
parent makes the property backed. A set visibility equal to the read one is
no asymmetry, and a default value is refused first.
--FILE--
<?php
$cases = [
    'get only' => "class C {\npublic private(set) int \$p {\nget {\nreturn 1;\n}\n}\n}",
    'set only' => "class C { public protected(set) int \$p { set { } } }",
    'abstract get' => "abstract class C { abstract public private(set) int \$p { get; } }",
    'interface' => "interface I {}\ninterface J extends I { public private(set) int \$p { set; } }",
    'trait' => "trait T { public private(set) int \$p { get => 1; } }",
    'anonymous class' => "\$o = new class { public protected(set) int \$p { set { } } };",
    'with a parent' => "class P {}\nclass C extends P {\npublic private(set) int \$p { set { } }\n}",
    'over a get-only virtual parent' => "class P { public int \$p { get => 1; } }\nclass C\nextends P {\npublic private(set) int \$p { get => 2; }\n}",
    'over an abstract parent' => "abstract class P { abstract public int \$p { get; } }\nclass C extends P { public private(set) int \$p { get => 2; } }",
    'inherits the missing set hook' => "class P { public protected(set) int \$p { get => 1; set { } } }\nclass C extends P { public protected(set) int \$p { get => 2; } }\necho 'accepted';",
    'over a backed parent' => "class P { public protected(set) int \$p = 1; }\nclass C extends P { public protected(set) int \$p { get => 2; } }\necho 'accepted';",
    'both hooks' => "class C { public private(set) int \$p { get => 1; set { } } }\necho 'accepted';",
    'backed' => "class C { public private(set) int \$p { get => \$this->p; } }\necho 'accepted';",
    'equal set visibility' => "class C { private private(set) int \$p { get => 1; } }\necho 'accepted';",
    'public(set)' => "class C { public public(set) int \$p { get => 1; } }\necho 'accepted';",
    'a default first' => "class C { public private(set) int \$p = 3 { get => 1; } }",
];
foreach ($cases as $label => $code) {
    $f = tempnam(sys_get_temp_dir(), 'phlva');
    file_put_contents($f, "<?php\n" . $code . "\n");
    $out = (string)shell_exec(escapeshellarg(PHP_BINARY) . ' ' . escapeshellarg($f) . ' 2>&1');
    /* a diagnostic names the script with symlinks resolved -- macOS's temp
     * dir sits behind /private -- so both spellings are scrubbed */
    $out = str_replace([realpath($f), $f], 'FILE', $out);
    $out = trim(preg_replace('/^Stack trace:\n(#\d+ .*\n)*/m', '', $out));
    echo '### ', $label, "\n", ($out === '' ? '(no output)' : $out), "\n";
    unlink($f);
}
--EXPECT--
### get only
PHP Fatal error:  Read-only virtual property C::$p must not specify asymmetric visibility in FILE on line 6
### set only
PHP Fatal error:  Write-only virtual property C::$p must not specify asymmetric visibility in FILE on line 2
### abstract get
PHP Fatal error:  Read-only virtual property C::$p must not specify asymmetric visibility in FILE on line 2
### interface
PHP Fatal error:  Write-only virtual property J::$p must not specify asymmetric visibility in FILE on line 3
### trait
PHP Fatal error:  Read-only virtual property T::$p must not specify asymmetric visibility in FILE on line 2
### anonymous class
PHP Fatal error:  Write-only virtual property class@anonymous::$p must not specify asymmetric visibility in FILE on line 2
### with a parent
PHP Fatal error:  Write-only virtual property C::$p must not specify asymmetric visibility in FILE on line 3
### over a get-only virtual parent
PHP Fatal error:  Read-only virtual property C::$p must not specify asymmetric visibility in FILE on line 3
### over an abstract parent
PHP Fatal error:  Read-only virtual property C::$p must not specify asymmetric visibility in FILE on line 3
### inherits the missing set hook
accepted
### over a backed parent
accepted
### both hooks
accepted
### backed
accepted
### equal set visibility
accepted
### public(set)
accepted
### a default first
PHP Fatal error:  Cannot specify default value for virtual hooked property C::$p in FILE on line 2
