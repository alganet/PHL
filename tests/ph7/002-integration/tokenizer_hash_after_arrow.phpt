--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
token_get_all() reads a `#[` after `->` or `?->` as a comment, after `::` or elsewhere as an attribute
--FILE--
<?php
foreach (token_get_all("<?php \$o->#[A]\np; \$o?->#[B] x\nq; \$o-> # c\nr; \$o::#[D] E; #[C] function f(){}") as $t) {
    echo is_array($t) ? token_name($t[0]) . "=" . json_encode($t[1]) : $t, "\n";
}
--EXPECT--
T_OPEN_TAG="<?php "
T_VARIABLE="$o"
T_OBJECT_OPERATOR="->"
T_COMMENT="#[A]"
T_WHITESPACE="\n"
T_STRING="p"
;
T_WHITESPACE=" "
T_VARIABLE="$o"
T_NULLSAFE_OBJECT_OPERATOR="?->"
T_COMMENT="#[B] x"
T_WHITESPACE="\n"
T_STRING="q"
;
T_WHITESPACE=" "
T_VARIABLE="$o"
T_OBJECT_OPERATOR="->"
T_WHITESPACE=" "
T_COMMENT="# c"
T_WHITESPACE="\n"
T_STRING="r"
;
T_WHITESPACE=" "
T_VARIABLE="$o"
T_DOUBLE_COLON="::"
T_ATTRIBUTE="#["
T_STRING="D"
]
T_WHITESPACE=" "
T_STRING="E"
;
T_WHITESPACE=" "
T_ATTRIBUTE="#["
T_STRING="C"
]
T_WHITESPACE=" "
T_FUNCTION="function"
T_WHITESPACE=" "
T_STRING="f"
(
)
{
}
