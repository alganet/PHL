--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionProperty's __toString marks a final property hook
--FILE--
<?php
class Hooked {
    public string $name {
        final get => 'n';
        set => $value;
    }
    public string $code {
        get => 'c';
        final set { $this->code = $value; }
    }
    public string $both {
        final get => 'b';
        final set => $value;
    }
    public string $plain { get => 'p'; }
}
foreach (['name', 'code', 'both', 'plain'] as $prop) {
    echo new ReflectionProperty('Hooked', $prop);
}
?>
--EXPECT--
Property [ public string $name { final get; set; } ]
Property [ public string $code { get; final set; } ]
Property [ public string $both { final get; final set; } ]
Property [ public virtual string $plain { get; } ]
