/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * This file implement a hand-coded, thread-safe, full-reentrant and highly-efficient
 * expression parser for the PH7 engine.
 * Besides from the one introudced by PHP (Over 60), the PH7 engine have introduced three new
 * operators. These are 'eq', 'ne' and the comma operator ','.
 * The eq and ne operators are borrowed from the Perl world. They are used for strict
 * string comparison. The reason why they have been implemented in the PH7 engine
 * and introduced as an extension to the PHP programming language is due to the confusion
 * introduced by the standard PHP comparison operators ('==' or '===') especially if you
 * are comparing strings with numbers.
 * Take the following example:
 * var_dump( 0xFF == '255' ); // bool(true) ???
 * // use the type equal operator by adding a single space to one of the operand
 * var_dump( '255  ' === '255' ); //bool(true) depending on the PHP version
 * That is, if one of the operand looks like a number (either integer or float) then PHP
 * will internally convert the two operands to numbers and then a numeric comparison is performed.
 * This is what the PHP language reference manual says:
 * If you compare a number with a string or the comparison involves numerical strings, then each
 * string is converted to a number and the comparison performed numerically.
 * Bummer, if you ask me,this is broken, badly broken. I mean,the programmer cannot dictate
 * it's comparison rule, it's the underlying engine who decides in it's place and perform
 * the internal conversion. In most cases,PHP developers wants simple string comparison and they
 * are stuck to use the ugly and inefficient strcmp() function and it's variants instead.
 * This is the big reason why we have introduced these two operators.
 * The eq operator is used to compare two strings byte per byte. If you came from the C/C++ world
 * think of this operator as a barebone implementation of the memcmp() C standard library function.
 * Keep in mind that if you are comparing two ASCII strings then the capital letters and their lowercase
 * letters are completely different and so this example will output false.
 * var_dump('allo' eq 'Allo'); //bool(FALSE)
 * The ne operator perform the opposite operation of the eq operator and is used to test for string
 * inequality. This example will output true
 * var_dump('allo' ne 'Allo'); //bool(TRUE) unequal strings
 * The eq operator return a Boolean true if and only if the two strings are identical while the
 * ne operator return a Boolean true if and only if the two strings are different. Otherwise
 * a Boolean false is returned (equal strings).
 * Note that the comparison is performed only if the two strings are of the same length.
 * Otherwise the eq and ne operators return a Boolean false without performing any comparison
 * and avoid us wasting CPU time for nothing.
 * Again remember that we talk about a low level byte per byte comparison and nothing else.
 * Also remember that zero length strings are always equal.
 *
 * Again, another powerful mechanism borrowed from the C/C++ world and introduced as an extension
 * to the PHP programming language.
 * A comma expression contains two operands of any type separated by a comma and has left-to-right
 * associativity. The left operand is fully evaluated, possibly producing side effects, and its
 * value, if there is one, is discarded. The right operand is then evaluated. The type and value
 * of the result of a comma expression are those of its right operand, after the usual unary conversions.
 * Any number of expressions separated by commas can form a single expression because the comma operator
 * is associative. The use of the comma operator guarantees that the sub-expressions will be evaluated
 * in left-to-right order, and the value of the last becomes the value of the entire expression.
 * The following example assign the value 25 to the variable $a, multiply the value of $a with 2
 * and assign the result to variable $b and finally we call a test function to output the value
 * of $a and $b. Keep-in mind that all theses operations are done in a single expression using
 * the comma operator to create side effect.
 * $a = 25,$b = $a << 1 ,test();
 * //Output the value of $a and $b
 * function test(){
 *	 global $a,$b;
 *	 echo "\$a = $a \$b= $b\n"; // You should see: $a = 25 $b = 50
 * }
 *
 * For a full discussions on these extensions, please refer to  offical
 * documentation(http://ph7.symisc.net/features.html) or visit the offical forums
 * (http://forums.symisc.net/) if you want to share your point of view.
 *
 * Exprressions: According to the PHP language reference manual
 *
 * Expressions are the most important building stones of PHP. In PHP, almost anything you write is an expression.
 * The simplest yet most accurate way to define an expression is "anything that has a value".
 * The most basic forms of expressions are constants and variables. When you type "$a = 5", you're assigning
 * '5' into $a. '5', obviously, has the value 5, or in other words '5' is an expression with the value of 5
 * (in this case, '5' is an integer constant).
 * After this assignment, you'd expect $a's value to be 5 as well, so if you wrote $b = $a, you'd expect
 * it to behave just as if you wrote $b = 5. In other words, $a is an expression with the value of 5 as well.
 * If everything works right, this is exactly what will happen.
 * Slightly more complex examples for expressions are functions. For instance, consider the following function:
 * <?php
 * function foo ()
 * {
 *   return 5;
 * }
 * ?>
 * Assuming you're familiar with the concept of functions (if you're not, take a look at the chapter about functions)
 * you'd assume that typing $c = foo() is essentially just like writing $c = 5, and you're right.
 * Functions are expressions with the value of their return value. Since foo() returns 5, the value of the expression
 * 'foo()' is 5. Usually functions don't just return a static value but compute something.
 * Of course, values in PHP don't have to be integers, and very often they aren't.
 * PHP supports four scalar value types: integer values, floating point values (float), string values and boolean values
 * (scalar values are values that you can't 'break' into smaller pieces, unlike arrays, for instance).
 * PHP also supports two composite (non-scalar) types: arrays and objects. Each of these value types can be assigned
 * into variables or returned from functions.
 * PHP takes expressions much further, in the same way many other languages do. PHP is an expression-oriented language
 * in the sense that almost everything is an expression. Consider the example we've already dealt with, '$a = 5'.
 * It's easy to see that there are two values involved here, the value of the integer constant '5', and the value
 * of $a which is being updated to 5 as well. But the truth is that there's one additional value involved here
 * and that's the value of the assignment itself. The assignment itself evaluates to the assigned value, in this case 5.
 * In practice, it means that '$a = 5', regardless of what it does, is an expression with the value 5. Thus, writing
 * something like '$b = ($a = 5)' is like writing '$a = 5; $b = 5;' (a semicolon marks the end of a statement).
 * Since assignments are parsed in a right to left order, you can also write '$b = $a = 5'.
 * Another good example of expression orientation is pre- and post-increment and decrement.
 * Users of PHP and many other languages may be familiar with the notation of variable++ and variable--.
 * These are increment and decrement operators. In PHP, like in C, there are two types of increment - pre-increment
 * and post-increment. Both pre-increment and post-increment essentially increment the variable, and the effect
 * on the variable is identical. The difference is with the value of the increment expression. Pre-increment, which is written
 * '++$variable', evaluates to the incremented value (PHP increments the variable before reading its value, thus the name 'pre-increment').
 * Post-increment, which is written '$variable++' evaluates to the original value of $variable, before it was incremented
 * (PHP increments the variable after reading its value, thus the name 'post-increment').
 * A very common type of expressions are comparison expressions. These expressions evaluate to either FALSE or TRUE.
 * PHP supports > (bigger than), >= (bigger than or equal to), == (equal), != (not equal), < (smaller than) and <= (smaller than or equal to).
 * The language also supports a set of strict equivalence operators: === (equal to and same type) and !== (not equal to or not same type).
 * These expressions are most commonly used inside conditional execution, such as if statements.
 * The last example of expressions we'll deal with here is combined operator-assignment expressions.
 * You already know that if you want to increment $a by 1, you can simply write '$a++' or '++$a'.
 * But what if you want to add more than one to it, for instance 3? You could write '$a++' multiple times, but this is obviously not a very
 * efficient or comfortable way. A much more common practice is to write '$a = $a + 3'. '$a + 3' evaluates to the value of $a plus 3
 * and is assigned back into $a, which results in incrementing $a by 3. In PHP, as in several other languages like C, you can write
 * this in a shorter way, which with time would become clearer and quicker to understand as well. Adding 3 to the current value of $a
 * can be written '$a += 3'. This means exactly "take the value of $a, add 3 to it, and assign it back into $a".
 * In addition to being shorter and clearer, this also results in faster execution. The value of '$a += 3', like the value of a regular
 * assignment, is the assigned value. Notice that it is NOT 3, but the combined value of $a plus 3 (this is the value that's assigned into $a).
 * Any two-place operator can be used in this operator-assignment mode, for example '$a -= 5' (subtract 5 from the value of $a), '$b *= 7'
 * (multiply the value of $b by 7), etc.
 * There is one more expression that may seem odd if you haven't seen it in other languages, the ternary conditional operator:
 * <?php
 * $first ? $second : $third
 * ?>
 * If the value of the first subexpression is TRUE (non-zero), then the second subexpression is evaluated, and that is the result
 * of the conditional expression. Otherwise, the third subexpression is evaluated, and that is the value.
 */
/* Operators associativity */
#define EXPR_OP_ASSOC_LEFT   0x01 /* Left associative operator */
#define EXPR_OP_ASSOC_RIGHT  0x02 /* Right associative operator */
#define EXPR_OP_NON_ASSOC    0x04 /* Non-associative operator */
/*
 * Operators table
 * This table is sorted by operators priority (highest to lowest) according
 * the PHP language reference manual.
 * PH7 implements all the 60 PHP operators and have introduced the eq and ne operators.
 * The operators precedence table have been improved dramatically so that you can do same
 * amazing things now such as array dereferencing,on the fly function call,anonymous function
 * as array values,class member access on instantiation and so on.
 * Refer to the following page for a full discussion on these improvements:
 * http://ph7.symisc.net/features.html#improved_precedence
 */
static const char * ExprStrayCloser(ph7_gen_state *pGen);
static const ph7_expr_op aOpTable[] = {
	/* Precedence 1: non-associative */
	{ {"new",sizeof("new")-1},     EXPR_OP_NEW,   1, EXPR_OP_NON_ASSOC, PH7_OP_NEW  },
	{ {"clone",sizeof("clone")-1}, EXPR_OP_CLONE, 1, EXPR_OP_NON_ASSOC, PH7_OP_CLONE},
	                              /* Postfix operators */
	/* Precedence 2(Highest),left-associative */
	{ {"->",sizeof(char)*2}, EXPR_OP_ARROW,     2, EXPR_OP_ASSOC_LEFT , PH7_OP_MEMBER},
	{ {"?->",sizeof(char)*3},EXPR_OP_NULLSAFE_ARROW, 2, EXPR_OP_ASSOC_LEFT, PH7_OP_MEMBER},
	{ {"::",sizeof(char)*2}, EXPR_OP_DC,        2, EXPR_OP_ASSOC_LEFT , PH7_OP_MEMBER},
	{ {"[",sizeof(char)},    EXPR_OP_SUBSCRIPT, 2, EXPR_OP_ASSOC_LEFT , PH7_OP_LOAD_IDX},
	/* Precedence 3,non-associative  */
	{ {"++",sizeof(char)*2}, EXPR_OP_INCR, 3, EXPR_OP_NON_ASSOC , PH7_OP_INCR},
	{ {"--",sizeof(char)*2}, EXPR_OP_DECR, 3, EXPR_OP_NON_ASSOC , PH7_OP_DECR},
	                              /* Unary operators */
	/* Precedence 4,right-associative  */
	{ {"-",sizeof(char)},                 EXPR_OP_UMINUS,    4, EXPR_OP_ASSOC_RIGHT, PH7_OP_UMINUS },
	{ {"+",sizeof(char)},                 EXPR_OP_UPLUS,     4, EXPR_OP_ASSOC_RIGHT, PH7_OP_UPLUS },
	{ {"~",sizeof(char)},                 EXPR_OP_BITNOT,    4, EXPR_OP_ASSOC_RIGHT, PH7_OP_BITNOT },
	{ {"!",sizeof(char)},                 EXPR_OP_LOGNOT,    4, EXPR_OP_ASSOC_RIGHT, PH7_OP_LNOT },
	{ {"@",sizeof(char)},                 EXPR_OP_ALT,       4, EXPR_OP_ASSOC_RIGHT, PH7_OP_ERR_CTRL},
	                             /* Cast operators */
	{ {"(int)",    sizeof("(int)")-1   }, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_CVT_INT  },
	{ {"(bool)",   sizeof("(bool)")-1  }, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_CVT_BOOL },
	{ {"(string)", sizeof("(string)")-1}, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_CVT_STR  },
	{ {"(float)",  sizeof("(float)")-1 }, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_CVT_REAL },
	{ {"(array)",  sizeof("(array)")-1 }, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_CVT_ARRAY},
	{ {"(object)", sizeof("(object)")-1}, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_CVT_OBJ  },
	{ {"(unset)",  sizeof("(unset)")-1 }, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_CVT_NULL },
	/* php 8 REMOVED `(real)`, and removed it in the SCANNER: the cast token is still
	 * matched and then refused outright, with a sentence of its own. Kept as a row so
	 * the token has an operator to hang on; the refusal is raised where the chunk is
	 * tokenized, before any of it compiles. */
	{ {"(real)",   sizeof("(real)")-1  }, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_CVT_REAL },
	/* php 8.5's `(void)`: not a conversion at all — it converts nothing and answers
	 * the operand — but it sits exactly where a cast sits and binds exactly as
	 * tightly. Only the codegen's `for`-clause pass ever hands a token this row
	 * (GenStateEnableClauseVoidCasts): php's grammar takes `(void)` at the head of
	 * an expression STATEMENT and at the head of each `for` clause element, and
	 * NOWHERE else, so the token is otherwise left unrecognized on purpose. */
	{ {"(void)",   sizeof("(void)")-1  }, EXPR_OP_TYPECAST, 4, EXPR_OP_ASSOC_RIGHT, PH7_OP_NOOP     },
	                           /* Binary operators */
	/* Precedence 5,right-associative: exponentiation (PHP 5.6) */
	{ {"**",sizeof(char)*2}, EXPR_OP_POW, 5, EXPR_OP_ASSOC_RIGHT, PH7_OP_POW},
	/* Precedence 7,left-associative */
	{ {"instanceof",sizeof("instanceof")-1}, EXPR_OP_INSTOF, 7, EXPR_OP_NON_ASSOC, PH7_OP_IS_A},
	{ {"*",sizeof(char)}, EXPR_OP_MUL, 7, EXPR_OP_ASSOC_LEFT , PH7_OP_MUL},
	{ {"/",sizeof(char)}, EXPR_OP_DIV, 7, EXPR_OP_ASSOC_LEFT , PH7_OP_DIV},
	{ {"%",sizeof(char)}, EXPR_OP_MOD, 7, EXPR_OP_ASSOC_LEFT , PH7_OP_MOD},
	/* Precedence 8,left-associative */
	{ {"+",sizeof(char)}, EXPR_OP_ADD, 8,  EXPR_OP_ASSOC_LEFT, PH7_OP_ADD},
	{ {"-",sizeof(char)}, EXPR_OP_SUB, 8,  EXPR_OP_ASSOC_LEFT, PH7_OP_SUB},
	/* Precedence 6 -- linked AFTER 9, see ExprMakeTree's aBinPass: php 8's `.` sits
	 * below the arithmetic and the shifts */
	{ {".",sizeof(char)}, EXPR_OP_DOT, 6,  EXPR_OP_ASSOC_LEFT, PH7_OP_CAT},
	/* Precedence 9,left-associative */
	{ {"<<",sizeof(char)*2}, EXPR_OP_SHL, 9, EXPR_OP_ASSOC_LEFT, PH7_OP_SHL},
	{ {">>",sizeof(char)*2}, EXPR_OP_SHR, 9, EXPR_OP_ASSOC_LEFT, PH7_OP_SHR},
	/* PHP 8.5 pipe operator: `$x |> f(...)` desugars to `f($x)`. It binds
	 * looser than shift/arithmetic and tighter than comparison — PHP places it
	 * between precedence 9 and 10. We share level 9 (left-associative) so the
	 * generic binary tree-builder links it correctly; the actual codegen is
	 * custom (a one-argument call of the RHS callable), handled in
	 * GenStateEmitExprCode. iVmOp is 0 like the other codegen-only operators. */
	{ {"|>",sizeof(char)*2}, EXPR_OP_PIPE, 9, EXPR_OP_ASSOC_LEFT, 0},
	/* Precedence 10,non-associative */
	{ {"<",sizeof(char)},    EXPR_OP_LT,  10, EXPR_OP_NON_ASSOC, PH7_OP_LT},
	{ {">",sizeof(char)},    EXPR_OP_GT,  10, EXPR_OP_NON_ASSOC, PH7_OP_GT},
	{ {"<=",sizeof(char)*2}, EXPR_OP_LE,  10, EXPR_OP_NON_ASSOC, PH7_OP_LE},
	{ {">=",sizeof(char)*2}, EXPR_OP_GE,  10, EXPR_OP_NON_ASSOC, PH7_OP_GE},
	/* Precedence 11,non-associative: php's equality group, which `<=>` and
	 * `<>` belong to (`1 < 2 <=> 3` is `(1 < 2) <=> 3`; `1 <=> 2 == 0` is a
	 * parse error, as `1 == 2 == 0` is). */
	{ {"<=>",sizeof(char)*3},EXPR_OP_SPACESHIP, 11, EXPR_OP_NON_ASSOC, PH7_OP_SPACESHIP},
	{ {"<>",sizeof(char)*2}, EXPR_OP_NE,  11, EXPR_OP_NON_ASSOC, PH7_OP_NEQ},
	{ {"==",sizeof(char)*2},  EXPR_OP_EQ,  11, EXPR_OP_NON_ASSOC, PH7_OP_EQ},
	{ {"!=",sizeof(char)*2},  EXPR_OP_NE,  11, EXPR_OP_NON_ASSOC, PH7_OP_NEQ},
	{ {"===",sizeof(char)*3}, EXPR_OP_TEQ, 11, EXPR_OP_NON_ASSOC, PH7_OP_TEQ},
	{ {"!==",sizeof(char)*3}, EXPR_OP_TNE, 11, EXPR_OP_NON_ASSOC, PH7_OP_TNE},
	/* Precedence 12,left-associative */
	{ {"&",sizeof(char)}, EXPR_OP_BAND, 12, EXPR_OP_ASSOC_LEFT, PH7_OP_BAND},
	/* Precedence 12,left-associative. php puts `=&` at ASSIGNMENT level, looser than
	 * every comparison; this table cannot say that without moving the operator out of
	 * the pass that carries all of its own rules (the not-a-variable refusals, the
	 * unary hoist, the nullsafe screens), so the one shape the difference is visible in
	 * -- a comparison to its left -- is re-associated in that pass instead. See
	 * "php gives `=&` ASSIGNMENT precedence" in PH7_ExprMakeTree. */
	{ {"=&",sizeof(char)*2}, EXPR_OP_REF, 12, EXPR_OP_ASSOC_LEFT, PH7_OP_STORE_REF},
	                         /* Binary operators */
	/* Precedence 13,left-associative */
	{ {"^",sizeof(char)}, EXPR_OP_XOR,13, EXPR_OP_ASSOC_LEFT, PH7_OP_BXOR},
	/* Precedence 14,left-associative */
	{ {"|",sizeof(char)}, EXPR_OP_BOR,14, EXPR_OP_ASSOC_LEFT, PH7_OP_BOR},
	/* Precedence 15,left-associative */
	{ {"&&",sizeof(char)*2}, EXPR_OP_LAND,15, EXPR_OP_ASSOC_LEFT, PH7_OP_LAND},
	/* Precedence 16,left-associative */
	{ {"||",sizeof(char)*2}, EXPR_OP_LOR, 16, EXPR_OP_ASSOC_LEFT, PH7_OP_LOR},
	                      /* Null coalescing operator */
	/* Precedence 16 (same as ||),right-associative */
	{ {"??",sizeof(char)*2}, EXPR_OP_NULLC,  16, EXPR_OP_ASSOC_RIGHT, 0 /* short-circuit, handled in codegen */},
	                      /* Ternary operator */
	/* Precedence 17,left-associative */
    { {"?",sizeof(char)},    EXPR_OP_QUESTY, 17, EXPR_OP_ASSOC_LEFT, 0},
	                     /* Combined binary operators */
	/* Precedence 18,right-associative */
	{ {"=",sizeof(char)},     EXPR_OP_ASSIGN,     18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_STORE},
	{ {"+=",sizeof(char)*2},  EXPR_OP_ADD_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_ADD_STORE },
	{ {"-=",sizeof(char)*2},  EXPR_OP_SUB_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_SUB_STORE },
	{ {".=",sizeof(char)*2},  EXPR_OP_DOT_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_CAT_STORE },
	{ {"*=",sizeof(char)*2},  EXPR_OP_MUL_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_MUL_STORE },
	{ {"/=",sizeof(char)*2},  EXPR_OP_DIV_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_DIV_STORE },
	{ {"%=",sizeof(char)*2},  EXPR_OP_MOD_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_MOD_STORE },
	{ {"**=",sizeof(char)*3}, EXPR_OP_POW_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_POW_STORE },
	{ {"&=",sizeof(char)*2},  EXPR_OP_AND_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_BAND_STORE },
	{ {"|=",sizeof(char)*2},  EXPR_OP_OR_ASSIGN,  18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_BOR_STORE  },
	{ {"^=",sizeof(char)*2},  EXPR_OP_XOR_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_BXOR_STORE },
	{ {"<<=",sizeof(char)*3}, EXPR_OP_SHL_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_SHL_STORE },
	{ {">>=",sizeof(char)*3}, EXPR_OP_SHR_ASSIGN, 18,  EXPR_OP_ASSOC_RIGHT, PH7_OP_SHR_STORE },
	/* The escape in the literal below avoids the C trigraph for two question
	 * marks followed by '=' (which preprocesses to '#'). Do not collapse it
	 * back to a raw three-char literal — under -Wtrigraphs the build will
	 * either warn or be rewritten silently. The same applies anywhere else
	 * in this file: keep one of the question marks escaped. */
	{ {"?\?=",sizeof(char)*3},EXPR_OP_NULLC_ASSIGN,18, EXPR_OP_ASSOC_RIGHT, PH7_OP_NULLC_STORE },
	/* Precedence 19,left-associative */
	{ {"and",sizeof("and")-1},   EXPR_OP_LAND, 19, EXPR_OP_ASSOC_LEFT, PH7_OP_LAND},
	/* Precedence 20,left-associative */
	{ {"xor", sizeof("xor") -1}, EXPR_OP_LXOR, 20, EXPR_OP_ASSOC_LEFT, PH7_OP_LXOR},
	/* Precedence 21,left-associative */
	{ {"or",sizeof("or")-1},     EXPR_OP_LOR,  21, EXPR_OP_ASSOC_LEFT, PH7_OP_LOR},
	/* Precedence 22,left-associative [Lowest operator] */
	{ {",",sizeof(char)},        EXPR_OP_COMMA,22, EXPR_OP_ASSOC_LEFT, 0}, /* IMP-0139-COMMA: Symisc eXtension */
};
/* Function call operator need special handling */
static const ph7_expr_op sFCallOp = {{"(",sizeof(char)}, EXPR_OP_FUNC_CALL, 2, EXPR_OP_ASSOC_LEFT , PH7_OP_CALL};
/*
 * Check if the given token is a potential operator or not.
 * This function is called by the lexer each time it extract a token that may
 * look like an operator.
 * Return a structure [i.e: ph7_expr_op instnace ] that describe the operator on success.
 * Otherwise NULL.
 * Note that the function take care of handling ambiguity [i.e: whether we are dealing with
 * a binary minus or unary minus.]
 */
PH7_PRIVATE const ph7_expr_op *  PH7_ExprExtractOperator(SyString *pStr,SyToken *pLast)
{
	sxu32 n = 0;
	sxi32 rc;
	/* Do a linear lookup on the operators table */
	for(;;){
		if( n >= SX_ARRAYSIZE(aOpTable) ){
			break;
		}
		if( SyisAlpha(aOpTable[n].sOp.zString[0]) ){
			/* TICKET 1433-012: Alpha stream operators [i.e: and,or,xor,new...] */
			rc = SyStringCmp(pStr,&aOpTable[n].sOp,SyStrnicmp);
		}else{
			rc = SyStringCmp(pStr,&aOpTable[n].sOp,SyMemcmp);
		}
		if( rc == 0 ){
			if( aOpTable[n].sOp.nByte != sizeof(char) || (aOpTable[n].iOp != EXPR_OP_UMINUS && aOpTable[n].iOp != EXPR_OP_UPLUS) || pLast == 0 ){
				/* There is no ambiguity here,simply return the first operator seen */
				return &aOpTable[n];
			}
			/* Handle ambiguity */
			if( pLast->nType & (PH7_TK_LPAREN/*'('*/|PH7_TK_OCB/*'{'*/|PH7_TK_OSB/*'['*/|PH7_TK_COLON/*:*/|PH7_TK_COMMA/*,'*/) ){
				/* Unary opertors have prcedence here over binary operators */
				return &aOpTable[n];
			}
			if( pLast->nType & PH7_TK_OP ){
				const ph7_expr_op *pOp = (const ph7_expr_op *)pLast->pUserData;
				/* Ticket 1433-31: Handle the '++','--' operators case */
				if( pOp->iOp != EXPR_OP_INCR && pOp->iOp != EXPR_OP_DECR ){
					/* Unary opertors have prcedence here over binary operators */
					return &aOpTable[n];
				}

			}
		}
		++n; /* Next operator in the table */
	}
	/* No such operator */
	return 0;
}
/*
 * Delimit a set of token stream.
 * This function take care of handling the nesting level and stops when it hit
 * the end of the input or the ending token is found and the nesting level is zero.
 */
PH7_PRIVATE void PH7_DelimitNestedTokens(SyToken *pIn,SyToken *pEnd,sxu32 nTokStart,sxu32 nTokEnd,SyToken **ppEnd)
{
	SyToken *pCur = pIn;
	sxi32 iNest = 1;
	for(;;){
		if( pCur >= pEnd ){
			break;
		}
		if( pCur->nType & nTokStart ){
			/* Increment nesting level */
			iNest++;
		}else if( pCur->nType & nTokEnd ){
			/* Decrement nesting level */
			iNest--;
			if( iNest <= 0 ){
				break;
			}
		}
		/* Advance cursor */
		pCur++;
	}
	/* Point to the end of the chunk */
	*ppEnd = pCur;
}
/*
 * Retrun TRUE if the given ID represent a language construct [i.e: print,echo..]. FALSE otherwise.
 * Note on reserved keywords.
 *  According to the PHP language reference manual:
 *   These words have special meaning in PHP. Some of them represent things which look like
 *   functions, some look like constants, and so on--but they're not, really: they are language
 *   constructs. You cannot use any of the following words as constants, class names, function
 *   or method names. Using them as variable names is generally OK, but could lead to confusion.
 */
PH7_PRIVATE int PH7_IsLangConstruct(sxu32 nKeyID,sxu8 bCheckFunc)
{
	if( nKeyID == PH7_TKWRD_ECHO || nKeyID == PH7_TKWRD_PRINT || nKeyID == PH7_TKWRD_INCLUDE
		|| nKeyID == PH7_TKWRD_INCONCE || nKeyID == PH7_TKWRD_REQUIRE || nKeyID == PH7_TKWRD_REQONCE
		){
			return TRUE;
	}
	if( bCheckFunc ){
		if(  nKeyID == PH7_TKWRD_ISSET || nKeyID == PH7_TKWRD_UNSET || nKeyID == PH7_TKWRD_EVAL
			|| nKeyID == PH7_TKWRD_EMPTY || nKeyID == PH7_TKWRD_ARRAY || nKeyID == PH7_TKWRD_LIST
			|| /* TICKET 1433-012 */ nKeyID == PH7_TKWRD_NEW || nKeyID == PH7_TKWRD_CLONE  ){
				return TRUE;
		}
	}
	/* Not a language construct */
	return FALSE;
}
/* Forward declarations */
static const char * ExprArgumentTail(ph7_gen_state *pGen,const SyToken *pTok);
static sxi32 ExprFirstAdjacentOperand(ph7_expr_node **apNode,sxi32 nToken,int *pbInQuesty);
static sxi32 ExprAssignToTermBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iTo,const char **pzTail);
static sxi32 ExprRefSourceRefusedBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iTo,const char **pzTail);
static sxi32 ExprRefusedBeforeStrayCloser(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iCloser);
static sxi32 ExprStrayColonBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iTo);
static int ExprWordIsMemberOrVariableName(ph7_gen_state *pGen,const SyToken *pWord);
static const char * ExprNoNodeTail(ph7_gen_state *pGen,SyToken *pTok,int iLastWasTerm);
static int ExprTokenEndsOperand(const SyToken *pTok);
static int ExprLevelIsLiteral(ph7_gen_state *pGen,const SyToken *pOpen);
static int ExprTokenIsPostfixStep(ph7_gen_state *pGen,const SyToken *pTok);
static int ExprColonIsStray(ph7_gen_state *pGen,const SyToken *pColon);
static sxi32 ExprStrayColonBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iTo);
static int ExprSeenColonIsStray(SySet *pSeen,const SyToken *pColon);
static int ExprYieldFromAt(ph7_gen_state *pGen,const SyToken *pTok);
static const char * ExprStrayCloser(ph7_gen_state *pGen);
static int ExprInIssetArguments(ph7_gen_state *pGen,const SyToken *pTok);
static sxi32 ExprFirstStrayMark(ph7_expr_node **apNode,sxi32 iFrom,sxi32 iTo,int bComma);
static sxi32 ExprMakeTree(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 nToken);
static int GenStateTokIsArrowOrDc(const SyToken *pTok);
static const char * ExprStrayWordTail(ph7_gen_state *pGen,const SyToken *pTok);
static int ExprFollowsNew(ph7_gen_state *pGen,const SyToken *pTok);
static int ExprInCallArguments(ph7_gen_state *pGen,const SyToken *pTok);
static int ExprDcInNewReference(ph7_gen_state *pGen,SyToken *pDc);
static int ExprDcAfterNewGroup(ph7_gen_state *pGen,const SyToken *pDc);
static sxi32 ExprAttrTargetRefused(ph7_gen_state *pGen,SyToken *pTok);
static sxi32 ExprUnterminatedList(ph7_gen_state *pGen,SyToken *pOpen);
static sxi32 ExprBareNestedList(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pTo);
static int GenStateListIsArrayElement(ph7_gen_state *pGen,SyToken *pOpen);
/*
 * Make sure we are dealing with a valid expression tree.
 * This function check for balanced parenthesis,braces,brackets and so on.
 * When errors,PH7 take care of generating the appropriate error message.
 * Return SXRET_OK on success. Any other return value indicates syntax error.
 */
/* TRUE when pWord is `isset` or `empty`, whose `(` must hold something: php's
 * grammar takes no empty list after either. */
static int ExprParenWantsOperand(const SyToken *pWord)
{
	sxu32 nKw;
	if( (pWord->nType & PH7_TK_KEYWORD) == 0 ){
		return 0;
	}
	nKw = (sxu32)SX_PTR_TO_INT(pWord->pUserData);
	return nKw == PH7_TKWRD_ISSET || nKw == PH7_TKWRD_EMPTY;
}
/*
 * php's grammar gives eval() and empty() exactly one expression and isset() a
 * list of at least one: an empty `()` is its parse error at the `)`, and a comma
 * in eval()/empty() at the comma. Answers that token for the keyword at pKw, or 0.
 */
static SyToken * ExprConstructListRefused(ph7_gen_state *pGen,SyToken *pKw)
{
	SyToken *p;
	sxu32 nKw;
	sxi32 iDepth = 0;
	if( (pKw->nType & PH7_TK_KEYWORD) == 0 || &pKw[2] >= pGen->pEnd || (pKw[1].nType & PH7_TK_LPAREN) == 0 ){
		return 0;
	}
	nKw = (sxu32)SX_PTR_TO_INT(pKw->pUserData);
	if( (nKw != PH7_TKWRD_ISSET && nKw != PH7_TKWRD_EMPTY && nKw != PH7_TKWRD_EVAL)
	 || ExprWordIsMemberOrVariableName(pGen,pKw) ){
		return 0;   /* `Suite::empty(...)`, `$o->eval()`: a method's name */
	}
	if( pKw[2].nType & PH7_TK_RPAREN ){
		return &pKw[2];
	}
	if( nKw == PH7_TKWRD_ISSET ){
		return 0;
	}
	for( p = &pKw[2] ; p < pGen->pEnd ; p++ ){
		if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iDepth++;
		}else if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			if( iDepth-- == 0 ){
				break;
			}
		}else if( iDepth == 0 && (p->nType & PH7_TK_COMMA) ){
			return p;
		}
	}
	return 0;
}
/*
 * php's isset(), empty(), eval() and exit()/die() are expressions its grammar
 * never dereferences: a `->`, `?->`, `::`, `[` or `(` written straight after the
 * `)` of one is its parse error, where PHL read and ran the dereference. Answers
 * that token, for the keyword at pKw, or 0.
 */
PH7_PRIVATE SyToken * PH7_ExprConstructDereferenced(ph7_gen_state *pGen,SyToken *pKw)
{
	SyToken *pClose = 0,*pNext;
	sxu32 nKw;
	if( (pKw->nType & PH7_TK_KEYWORD) == 0 || &pKw[1] >= pGen->pEnd || (pKw[1].nType & PH7_TK_LPAREN) == 0 ){
		return 0;
	}
	nKw = (sxu32)SX_PTR_TO_INT(pKw->pUserData);
	if( (nKw != PH7_TKWRD_ISSET && nKw != PH7_TKWRD_EMPTY && nKw != PH7_TKWRD_EVAL
	  && nKw != PH7_TKWRD_EXIT && nKw != PH7_TKWRD_DIE)
	 || ExprWordIsMemberOrVariableName(pGen,pKw) ){
		return 0;   /* `$o->empty()->x`: a method's name, as dereferencable as any */
	}
	PH7_DelimitNestedTokens(&pKw[2],pGen->pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
	if( pClose == 0 || &pClose[1] >= pGen->pEnd ){
		return 0;
	}
	pNext = &pClose[1];
	if( pNext->nType & (PH7_TK_OSB|PH7_TK_LPAREN) ){
		return pNext;
	}
	if( (pNext->nType & PH7_TK_OP)
	 && ( (pNext->sData.nByte == 2 && (SyMemcmp(pNext->sData.zString,"->",2) == 0 || SyMemcmp(pNext->sData.zString,"::",2) == 0))
	   || (pNext->sData.nByte == 3 && SyMemcmp(pNext->sData.zString,"?->",3) == 0) ) ){
		return pNext;
	}
	return 0;
}
/*
 * A closer for cOpen met while another kind of bracket is the innermost open one
 * (`$b[(])`): TRUE then. Otherwise it closes the innermost bracket, if any.
 */
static int ExprCloserCrosses(const char *aOpen,sxi32 *pnOpen,char cOpen)
{
	if( *pnOpen <= 0 ){
		return FALSE;   /* nothing open: the count below refuses it */
	}
	(*pnOpen)--;
	return *pnOpen < 64 && aOpen[*pnOpen] != cOpen;
}
/* php's scanner refuses that closer the moment it reads it. */
static sxi32 ExprCloserRefused(ph7_gen_state *pGen,SyToken *pCloser)
{
	const SyToken *pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	SyToken *pOpen;
	sxi32 iDepth = 0, rc;
	/* ...once its parser has read the elements of a call's or a literal's list
	 * the closer crosses (`printf("%d", ..., 1 ])` is the `,`) */
	for( pOpen = &pCloser[-1] ; pOpen > pBase ; pOpen-- ){
		if( pOpen->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( (pOpen->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) && iDepth-- == 0 ){
			break;
		}
	}
	{
		/* `isset ( , $b [ 0 )`: a call's or a construct's list opening on a comma,
		 * anywhere among the brackets still open, is php's error at it */
		SyToken *pOuter, *pComma = 0;
		sxi32 iOut = 0, nUnclosed = 0;
		for( pOuter = &pCloser[-1] ; pOuter > pBase && (pOuter->nType & (PH7_TK_SEMI)) == 0 ; pOuter-- ){
			if( pOuter->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
				iOut++;
			}else if( (pOuter->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) && iOut-- == 0 ){
				iOut = 0;   /* (an unclosed one: look past it too) */
				if( ++nUnclosed == 2 && pOuter != pOpen && (pOuter->nType & PH7_TK_LPAREN) && pOuter < pOpen
				 && (pOuter[-1].nType & PH7_TK_KEYWORD)
				 && ( SX_PTR_TO_INT(pOuter[-1].pUserData) == PH7_TKWRD_ISSET || SX_PTR_TO_INT(pOuter[-1].pUserData) == PH7_TKWRD_UNSET
				   || SX_PTR_TO_INT(pOuter[-1].pUserData) == PH7_TKWRD_EMPTY ) ){
					/* `isset ( $a , , $b [ 0 )`: the construct's arguments before the
					 * crossed bracket are read first */
					rc = PH7_GenProbeListElements(&(*pGen),&pOuter[1],pOpen,PH7_PROBE_SPLIT_COMMA,"\")\"");
					if( rc != SXRET_OK ){
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
				if( (pOuter->nType & PH7_TK_LPAREN) && (pOuter[1].nType & PH7_TK_COMMA)
				 && ( (ExprTokenEndsOperand(&pOuter[-1]) && (pOuter[-1].nType & PH7_TK_KEYWORD) == 0)
				   || ( (pOuter[-1].nType & PH7_TK_KEYWORD)
				     && ( SX_PTR_TO_INT(pOuter[-1].pUserData) == PH7_TKWRD_ISSET || SX_PTR_TO_INT(pOuter[-1].pUserData) == PH7_TKWRD_UNSET
				       || SX_PTR_TO_INT(pOuter[-1].pUserData) == PH7_TKWRD_EMPTY ) ) ) ){
					pComma = &pOuter[1];
				}
			}
		}
		if( pComma ){
			rc = PH7_GenSyntaxError(&(*pGen),pComma,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( pOpen > pBase && &pOpen[1] < pCloser
	 && ( ((pOpen->nType & PH7_TK_LPAREN) && ExprTokenEndsOperand(&pOpen[-1]) && (pOpen[-1].nType & PH7_TK_KEYWORD) == 0)
	   || ( (pOpen->nType & PH7_TK_LPAREN) && (pOpen[-1].nType & PH7_TK_KEYWORD)
	     && ( SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_ISSET || SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_UNSET
	       || SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_EMPTY ) )
	   || ((pOpen->nType & PH7_TK_OSB) && ExprLevelIsLiteral(pGen,pOpen)) ) ){
		rc = PH7_GenProbeListElements(&(*pGen),&pOpen[1],pCloser,(pOpen->nType & PH7_TK_LPAREN)
			? PH7_PROBE_SPLIT_COMMA|PH7_PROBE_LABELS : PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW,
			(pOpen->nType & PH7_TK_LPAREN) ? "\")\"" : "\"]\"");
		if( rc != SXRET_OK ){
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	rc = PH7_GenSyntaxError(&(*pGen),pCloser,0);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
static sxi32 ExprVerifyNodes(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 nNode)
{
	sxi32 iParen,iSquare,iQuesty,iBraces;
	/* The nesting depth each still-open '?' was seen at. A ternary's ':' is the one
	 * that stands at its OWN depth: `$c ? f(b: 2) : 'n'` opens its '?' outside the
	 * call and closes it outside, and the named argument's ':' one paren deeper is
	 * not it. Counting colons against a bare '?' tally spent the ternary's question
	 * mark on the argument LABEL, so the real ':' arrived with nothing open and
	 * `Syntax error: Unexpected token ':'` was a compile fatal on source php --
	 * nette/utils' Type::fromReflection() and Pest's own Mixins/Expectation.php.
	 * Only the unparenthesized form ever showed it: an enclosing '(' put the '?'
	 * and both colons at depths that happened to work out. */
	sxi32 aQuestyDepth[64];
	/* The brackets still open, innermost last: the three counts alone let an
	 * interleaving through (`$b[(])` balances each kind), and the tree passes
	 * below then cut a subscript or a group out of the wrong span. */
	char aOpen[64];
	sxi32 aOpenAt[64];   /* ...and the node each one is */
	sxi32 nOpen = 0;
	sxi32 i,rc;

	if( nNode > 0 && apNode[0]->pOp && (apNode[0]->pOp->iOp == EXPR_OP_ADD || apNode[0]->pOp->iOp == EXPR_OP_SUB) ){
		/* Fix and mark as an unary not binary plus/minus operator */
		apNode[0]->pOp = PH7_ExprExtractOperator(&apNode[0]->pStart->sData,0);
		apNode[0]->pStart->pUserData = (void *)apNode[0]->pOp;
	}
	for( i = 0 ; i < nNode ; ++i ){
		SyToken *pDeref = ExprConstructListRefused(pGen,apNode[i]->pStart);
		if( pDeref ){
			/* `eval()`, `isset()`, `eval(1, 2)`: named before anything after them */
			rc = PH7_GenSyntaxError(&(*pGen),pDeref,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		pDeref = PH7_ExprConstructDereferenced(pGen,apNode[i]->pStart);
		if( pDeref ){
			/* `isset($a)->b`: php's grammar dereferences no isset/empty/eval/exit,
			 * so its parser stops on the token after the `)` */
			const char *zTail = ExprArgumentTail(pGen,pDeref);
			if( zTail == 0 ){
				/* the innermost bracket open around it: a subscript's wants its `]` */
				SyToken *pBack;
				sxi32 iDepth = 0;
				for( pBack = &pDeref[-1] ; pBack >= apNode[0]->pStart ; pBack-- ){
					if( pBack->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						iDepth++;
					}else if( pBack->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						if( iDepth-- == 0 ){
							zTail = (pBack->nType & PH7_TK_OSB) ? "\"]\"" : 0;
							break;
						}
					}
				}
				if( pBack < apNode[0]->pStart ){
					zTail = ExprStrayCloser(pGen);
				}
			}
			rc = PH7_GenSyntaxError(&(*pGen),pDeref,zTail);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	iParen = iSquare = iQuesty = iBraces = 0;
	for( i = 0 ; i < nNode ; ++i ){
		if( apNode[i]->xCode == PH7_CompileShortArray || apNode[i]->xCode == PH7_CompileShortList ){
			/* Short array/list literal: brackets are self-contained, skip */
			continue;
		}
		if( apNode[i]->pStart->nType & PH7_TK_LPAREN /*'('*/){
			/* A short-array literal is a SELF-CONTAINED node whose start token is '['
			 * (its ']' was consumed), so the raw-token CSB test below can never see it —
			 * `[$obj, 'm']()` parsed the '(' as a grouping paren and silently DROPPED
			 * the call (the expression evaluated to the array). php invokes the literal
			 * array callable exactly like the variable-held form. */
			if( i > 0 && ( apNode[i-1]->xCode == PH7_CompileVariable || apNode[i-1]->xCode == PH7_CompileLiteral ||
				apNode[i-1]->xCode == PH7_CompileShortArray ||
				/* Marked so the call fold refuses it: php's parse error, where
				 * the '(' read as a grouping paren dropped the call. */
				apNode[i-1]->xCode == PH7_CompileNumLiteral || apNode[i-1]->xCode == PH7_CompileHereDoc ||
				apNode[i-1]->xCode == PH7_CompileNowDoc ||
				(apNode[i - 1]->pStart->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_RPAREN/*')'*/|PH7_TK_CSB/*']'*/|PH7_TK_CCB/*'}'*/))) ){
					/* Ticket 1433-033: Take care to ignore alpha-stream [i.e: or,xor] operators followed by an opening parenthesis.
					 * A self-contained short-array node is exempt: its start token is '[',
					 * which carries PH7_TK_OP as the subscript operator, but the node is a
					 * complete array-literal TERM — `[$obj, 'm'](...)` is a call. */
					if( (apNode[i - 1]->pStart->nType & PH7_TK_OP) == 0
					 || apNode[i-1]->xCode == PH7_CompileShortArray ){
						/* We are dealing with a postfix [i.e: function call]  operator
						 * not a simple left parenthesis. Mark the node.
						 */
						apNode[i]->pStart->nType |= PH7_TK_OP;
						apNode[i]->pStart->pUserData = (void *)&sFCallOp; /* Function call operator */
						apNode[i]->pOp = &sFCallOp;
					}
			}
			iParen++;
			if( nOpen < (sxi32)sizeof(aOpen) ){
				aOpen[nOpen] = '(';
				aOpenAt[nOpen] = i;
			}
			nOpen++;
		}else if( apNode[i]->pStart->nType & PH7_TK_RPAREN/*')*/){
			if( ExprCloserCrosses(aOpen,&nOpen,'(') ){
				return ExprCloserRefused(pGen,apNode[i]->pStart);
			}
			if( iParen <= 0 ){
				/* (what php's parser read before the stray closer speaks first:
				 * `[ 1 , => 2 ] ]`, `FOO = 1 )`) */
				rc = ExprRefusedBeforeStrayCloser(&(*pGen),apNode,i);
				if( rc == SXRET_OK )
				rc = PH7_GenUnmatchedCloser(&(*pGen),apNode[i]->pStart);
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				return rc;
			}
			iParen--;
		}else if( apNode[i]->pStart->nType & PH7_TK_OSB /*'['*/){
			iSquare++;
			if( nOpen < (sxi32)sizeof(aOpen) ){
				aOpen[nOpen] = '[';
				aOpenAt[nOpen] = i;
			}
			nOpen++;
		}else if (apNode[i]->pStart->nType & PH7_TK_CSB /*']'*/){
			if( ExprCloserCrosses(aOpen,&nOpen,'[') ){
				return ExprCloserRefused(pGen,apNode[i]->pStart);
			}
			if( iSquare <= 0 ){
				/* (what php's parser read before the stray closer speaks first:
				 * `[ 1 , => 2 ] ]`, `FOO = 1 )`) */
				rc = ExprRefusedBeforeStrayCloser(&(*pGen),apNode,i);
				if( rc == SXRET_OK )
				rc = PH7_GenUnmatchedCloser(&(*pGen),apNode[i]->pStart);
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				return rc;
			}
			iSquare--;
		}else if( apNode[i]->pStart->nType & PH7_TK_OCB /*'{'*/){
			/* only ever a member's name here (`$o->{$n}`): see PH7_ExprMakeTree */
			iBraces++;
			if( nOpen < (sxi32)sizeof(aOpen) ){
				aOpen[nOpen] = '{';
				aOpenAt[nOpen] = i;
			}
			nOpen++;
		}else if (apNode[i]->pStart->nType & PH7_TK_CCB /*'}'*/){
			if( ExprCloserCrosses(aOpen,&nOpen,'{') ){
				return ExprCloserRefused(pGen,apNode[i]->pStart);
			}
			if( iBraces <= 0 ){
				/* ...once a body before it has been read (`new class { function
				 * f() } }` is the method's missing body) */
				rc = ExprRefusedBeforeStrayCloser(&(*pGen),apNode,i);
				if( rc == SXRET_OK )
				rc = PH7_GenUnmatchedCloser(&(*pGen),apNode[i]->pStart);
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				return rc;
			}
			iBraces--;
		}else if ( apNode[i]->pStart->nType & PH7_TK_COLON ){
			sxi32 iDepth = iParen + iSquare + iBraces;
			if( iQuesty > 0
			 && ( iQuesty > (sxi32)SX_ARRAYSIZE(aQuestyDepth)
			   || aQuestyDepth[iQuesty - 1] == iDepth ) ){
				if( i > 0 && apNode[i-1]->pOp && apNode[i-1]->pLeft == 0 && apNode[i-1]->pRight == 0
				 && (apNode[i-1]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0
				 && apNode[i-1]->pOp->iPrec != 2   /* (any operator but a member/subscript/call one) */
				 && apNode[i-1]->pOp->iOp != EXPR_OP_QUESTY   /* (`?:`) */
				 && (apNode[i-1]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_COMMA)) == 0
				 && !( (apNode[i-1]->pOp->iOp == EXPR_OP_INCR || apNode[i-1]->pOp->iOp == EXPR_OP_DECR)
				    && i >= 2 && ( (apNode[i-2]->pOp == 0 && apNode[i-2]->xCode)
				      || (apNode[i-2]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ) ) ){
					/* (a `++`/`--` after a term is its postfix form, `$b++ :`) */
					/* `$a ? - : 1`, `$a ? $b & : 1`: an operator still wants its
					 * operand, and php names the colon in its place */
					rc = PH7_GenSyntaxError(&(*pGen),apNode[i]->pStart,0);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				iQuesty--;
			}else if( iParen <= 0 ){
				/* Colon outside parentheses with no matching '?' — syntax error.
				 * Colons inside parentheses may be named arguments (name: value)
				 * and are validated later by ExprProcessFuncArguments. Two operands
				 * side by side before it are php's error first (`$a b : 1`). */
				int bInQuesty;
				sxi32 iAdj = ExprFirstAdjacentOperand(apNode,i,&bInQuesty);
				const char *zAssignTail = 0;
				sxi32 iAssign = ExprAssignToTermBefore(&(*pGen),apNode,i,&zAssignTail);
				if( iAssign < 0 ){
					/* (...as are a by-ref source or a postfix step on no variable,
					 * `a ++ $i :`) */
					zAssignTail = ExprStrayCloser(pGen);
					iAssign = ExprRefSourceRefusedBefore(&(*pGen),apNode,iAdj >= 0 ? iAdj : i,&zAssignTail);
				}
				if( iAssign >= 0 && (iAdj < 0 || iAssign < iAdj) ){
					/* `FOO = : 1`: the write to a constant is refused first */
					rc = PH7_ExprProbeBodiesBefore(&(*pGen),apNode,iAssign);
					if( rc == SXRET_OK ){
						rc = PH7_GenSyntaxError(&(*pGen),apNode[iAssign]->pStart,zAssignTail);
					}
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				rc = PH7_ExprProbeBodiesBefore(&(*pGen),apNode,iAdj >= 0 ? iAdj : i);
				if( rc != SXRET_OK ){
					return rc;
				}
				{
					/* a group before it is read first, inside out: an empty one
					 * (`if ( ( ) :`) is php's error at its `)`, a broken one
					 * (`( -- ) :`) where its own reading stops -- a call's `()`
					 * follows a term instead */
					sxi32 j,m,nDepth;
					for( j = 0 ; j + 1 < i ; ++j ){
						if( (apNode[j]->pStart->nType & PH7_TK_LPAREN) && apNode[j]->pOp == 0
						 && (j == 0 || (apNode[j-1]->pOp && apNode[j-1]->pLeft == 0 && apNode[j-1]->pRight == 0
						               && (apNode[j-1]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0)
						            || (apNode[j-1]->pOp == 0 && (apNode[j-1]->pStart->nType & PH7_TK_COLON))) ){
							for( m = j + 1, nDepth = 0 ; m < i ; ++m ){
								if( apNode[m]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
									nDepth++;
								}else if( apNode[m]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
									if( nDepth-- == 0 ){
										break;
									}
								}
							}
							if( m >= i || (apNode[m]->pStart->nType & PH7_TK_RPAREN) == 0 ){
								continue;
							}
							if( m == j + 1 ){
								rc = PH7_GenSyntaxError(&(*pGen),apNode[m]->pStart,0);
								return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
							}
							rc = PH7_GenProbeExprSyntax(&(*pGen),&apNode[j]->pStart[1],apNode[m]->pStart,0);
							if( rc != SXRET_OK ){
								return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
							}
						}
					}
				}
				if( iAdj < 0 && ( i == 0
				 || ( (apNode[i-1]->pStart->nType & PH7_TK_OSB)   /* (a `[...]` literal is an operand) */
				   && apNode[i-1]->xCode != PH7_CompileShortArray && apNode[i-1]->xCode != PH7_CompileShortList )
				 || ( apNode[i-1]->pOp && apNode[i-1]->pOp->iPrec != 2
				 && (apNode[i-1]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0
				 && !( (apNode[i-1]->pOp->iOp == EXPR_OP_INCR || apNode[i-1]->pOp->iOp == EXPR_OP_DECR)
				    && i >= 2 && ( (apNode[i-2]->pOp == 0 && apNode[i-2]->xCode)
				      || (apNode[i-2]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ) ) ) ) ){
					/* where an operand was to start (`const A = : 1`), only a
					 * position that may close at once names its closer */
					rc = PH7_GenSyntaxError(&(*pGen),apNode[i]->pStart,ExprNoNodeTail(pGen,apNode[i]->pStart,0));
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( iAdj < 0 && i > 0 && apNode[i-1]->pOp == 0 && apNode[i-1]->xCode == PH7_CompileYield
				 && apNode[i-1]->pEnd > apNode[i-1]->pStart && ExprYieldFromAt(pGen,&apNode[i-1]->pEnd[-1]) ){
					/* `yield from :`: the operand `yield from` takes is owed there,
					 * and php names the colon wanting nothing */
					rc = PH7_GenSyntaxError(&(*pGen),apNode[i]->pStart,0);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( iAdj < 0 && nOpen > 0 && nOpen <= (sxi32)sizeof(aOpen) && aOpen[nOpen-1] == '[' ){
					/* after an operand inside a subscript or an array literal
					 * (`$a[1 :]`, `[1 : 2]`) */
					rc = PH7_GenSyntaxError(&(*pGen),apNode[i]->pStart,"\"]\"");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				rc = PH7_GenSyntaxError(&(*pGen),iAdj >= 0 ? apNode[iAdj]->pStart : apNode[i]->pStart,
					(iAdj >= 0 && bInQuesty) ? 0 : ExprStrayCloser(pGen));
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				return rc;
			}
		}else if( apNode[i]->pStart->nType & PH7_TK_OP ){
			const ph7_expr_op *pOp = (const ph7_expr_op *)apNode[i]->pOp;
			if( pOp->iOp == EXPR_OP_QUESTY ){
				if( iQuesty < (sxi32)SX_ARRAYSIZE(aQuestyDepth) ){
					aQuestyDepth[iQuesty] = iParen + iSquare + iBraces;
				}
				iQuesty++;
			}else if( i > 0 && (pOp->iOp == EXPR_OP_UMINUS || pOp->iOp == EXPR_OP_UPLUS)){
				if( apNode[i-1]->xCode == PH7_CompileVariable || apNode[i-1]->xCode == PH7_CompileLiteral ){
					sxi32 iExprOp = EXPR_OP_SUB; /* Binary minus */
					sxu32 n = 0;
					if( pOp->iOp == EXPR_OP_UPLUS ){
						iExprOp = EXPR_OP_ADD; /* Binary plus */
					}
					/*
					 * TICKET 1433-013: This is a fix around an obscure bug when the user uses
					 * a variable name which is an alpha-stream operator [i.e: $and,$xor,$eq..].
					 */
					while( n < SX_ARRAYSIZE(aOpTable) && aOpTable[n].iOp != iExprOp ){
						++n;
					}
					pOp = &aOpTable[n];
					/* Mark as binary '+' or '-',not an unary */
					apNode[i]->pOp = pOp;
					apNode[i]->pStart->pUserData = (void *)pOp;
				}
			}
		}
	}
	/* An unmatched `?` is left to ExprMakeTree: php names the first token its then
	 * expression cannot take, which only the tree knows. */
	if( iParen != 0 || iSquare != 0 || iBraces != 0){
		/* The token php stops on is the statement's terminator, past this slice;
		 * inside an argument list it still wants the list's `)`. */
		SyToken *pStop = PH7_ExprTokenInStream(pGen,pGen->pEnd);
		/* Two operands side by side -- at this level, or inside a bracket left open
		 * (`($a $b;`, `f(1, $a $b;`) -- are php's error at the second, wherever
		 * it stands before the end: the earliest, and what its level wanted */
		sxi32 iAdj,iLimit;
		const char *zAdjTail = 0;
		{
			int bInQuesty;
			sxi32 k,nUnclosed = 0;
			sxi32 aUnclosed[64];
			iAdj = ExprFirstAdjacentOperand(apNode,nNode,&bInQuesty);
			if( iAdj >= 0 ){
				zAdjTail = bInQuesty ? 0 : ExprStrayCloser(pGen);
			}
			for( k = 0 ; k < nNode ; ++k ){
				if( (apNode[k]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) && apNode[k]->pLeft == 0
				 && apNode[k]->xCode != PH7_CompileShortArray && apNode[k]->xCode != PH7_CompileShortList ){
					if( nUnclosed < (sxi32)SX_ARRAYSIZE(aUnclosed) ){
						aUnclosed[nUnclosed] = k;
					}
					nUnclosed++;
				}else if( (apNode[k]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) && apNode[k]->pLeft == 0 ){
					nUnclosed--;
				}
			}
			for( k = 0 ; k < nUnclosed && k < (sxi32)SX_ARRAYSIZE(aUnclosed) ; ++k ){
				sxi32 iOpen = aUnclosed[k];
				sxi32 r = ExprFirstAdjacentOperand(&apNode[iOpen + 1],nNode - iOpen - 1,&bInQuesty);
				if( r >= 0 && (iAdj < 0 || iOpen + 1 + r < iAdj) ){
					iAdj = iOpen + 1 + r;
					zAdjTail = (bInQuesty || ((apNode[iOpen]->pStart->nType & PH7_TK_LPAREN) && apNode[iOpen]->pOp == 0)
					            || (apNode[iOpen]->pStart->nType & PH7_TK_OCB))   /* a braced name `->{` */
						? 0 : ((apNode[iOpen]->pStart->nType & PH7_TK_LPAREN) ? "\")\"" : "\"]\"");
				}
			}
		}
		iLimit = iAdj >= 0 ? iAdj : nNode;
		{
			/* a write to a constant before it all is php's error first (`( (
			 * ticks = 1 ) { echo 1 ;`) */
			const char *zAssignTail = 0;
			sxi32 iAssign = ExprAssignToTermBefore(&(*pGen),apNode,iLimit,&zAssignTail);
			if( iAssign >= 0 ){
				rc = PH7_ExprProbeBodiesBefore(&(*pGen),apNode,iAssign);
				if( rc == SXRET_OK ){
					rc = PH7_GenSyntaxError(&(*pGen),apNode[iAssign]->pStart,zAssignTail);
				}
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		for( i = 0 ; i < iLimit ; ++i ){
			const ph7_expr_op *pMember = apNode[i]->pOp;
			if( pMember && apNode[i]->pLeft == 0
			 && (pMember->iOp == EXPR_OP_ARROW || pMember->iOp == EXPR_OP_NULLSAFE_ARROW || pMember->iOp == EXPR_OP_DC)
			 && ( i == 0
			   || ( (apNode[i-1]->xCode == 0 || apNode[i-1]->pOp)
			     && (apNode[i-1]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0 ) ) ){
				/* ...unless a member operator with no object came first (`f(?-> c`):
				 * php's parser names it before it reaches the end */
				rc = PH7_GenSyntaxError(&(*pGen),apNode[i]->pStart,ExprNoNodeTail(pGen,apNode[i]->pStart,0));
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pMember && apNode[i]->pLeft == 0
			 && (pMember->iOp == EXPR_OP_ARROW || pMember->iOp == EXPR_OP_NULLSAFE_ARROW || pMember->iOp == EXPR_OP_DC)
			 && PH7_ExprTokenInStream(pGen,&apNode[i]->pStart[1])
			 && (apNode[i]->pStart[1].nType & (PH7_TK_LPAREN|PH7_TK_OSB)) ){
				/* ...or a member operator a bracket follows (`$a->( 1 ;`): no member
				 * name, and php names the bracket in its place */
				rc = PH7_GenSyntaxError(&(*pGen),&apNode[i]->pStart[1],pMember->iOp == EXPR_OP_DC ? 0
					: "identifier or variable or \"{\" or \"$\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		for( i = 0 ; i < iLimit ; ++i ){
			if( apNode[i]->pOp == 0
			 && ( apNode[i]->xCode == PH7_CompileThrowExpr || apNode[i]->xCode == PH7_CompileYield
			   || apNode[i]->xCode == PH7_CompileLangConstruct ) ){
				/* ...or a `throw`, `yield` or `print` whose operand ran over a `;`
				 * (`$a -> { throw 1 ;`): php's parser stops on it */
				SyToken *pSemi;
				for( pSemi = apNode[i]->pStart ; pSemi < apNode[i]->pEnd ; pSemi++ ){
					if( pSemi->nType & PH7_TK_SEMI ){
						rc = PH7_GenSyntaxError(&(*pGen),pSemi,0);
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
			}
		}
		for( i = 0 ; i + 1 < iLimit ; ++i ){
			if( (apNode[i]->pStart->nType == PH7_TK_LPAREN
			     || ( (apNode[i]->pStart->nType & PH7_TK_LPAREN) && i > 0
			       && ExprParenWantsOperand(apNode[i-1]->pStart) ))
			 && apNode[i]->pLeft == 0
			 && (apNode[i+1]->pStart->nType & PH7_TK_RPAREN) && apNode[i+1]->pLeft == 0 ){
				/* ...unless a `()` holding nothing came first (`h(();`, `h(isset();`):
				 * php's parser stops on its `)` before it reaches the end */
				rc = PH7_GenSyntaxError(&(*pGen),apNode[i+1]->pStart,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		for( i = 1 ; i < iLimit ; ++i ){
			const ph7_expr_node *pOpBefore = apNode[i-1];
			if( (apNode[i]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB)) && apNode[i]->pLeft == 0
			 && pOpBefore->pOp && pOpBefore->pLeft == 0 && pOpBefore->pRight == 0
			 && (pOpBefore->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_COMMA)) == 0
			 && pOpBefore->pOp->iVmOp != PH7_OP_MEMBER
			 && !( (pOpBefore->pOp->iOp == EXPR_OP_INCR || pOpBefore->pOp->iOp == EXPR_OP_DECR)
			    && i >= 2 && ( (apNode[i-2]->pOp == 0 && apNode[i-2]->xCode)
			      || (apNode[i-2]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ) ) ){
				/* ...or an operator still owed its operand met a closer (`( $c . )
				 * array`): php's parser names the closer before it reaches the end */
				rc = PH7_GenSyntaxError(&(*pGen),apNode[i]->pStart,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		for( i = 0 ; i < iLimit ; ++i ){
			const SyToken *pWord = apNode[i]->pStart;
			if( PH7_ReservedWordKind(pWord) == PH7_RSV_PREFIX
			 && !( pWord->sData.nByte == sizeof("clone")-1
			    && SyStrnicmp(pWord->sData.zString,"clone",sizeof("clone")-1) == 0 )
			 && PH7_ExprTokenInStream(pGen,(SyToken *)&pWord[2])
			 && (pWord[1].nType & PH7_TK_LPAREN) && (pWord[2].nType & PH7_TK_RPAREN) ){
				/* ...or a construct word over an empty group (`h(print();`): no call,
				 * and php names the group's `)` */
				rc = PH7_GenSyntaxError(&(*pGen),(SyToken *)&pWord[2],0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		{
			/* ...unless a grouping paren holds a comma or a stray `:` (`($a, $b;`,
			 * `f(($a, $b);`), or a call's argument a stray `:` (`f(1 : echo`): php's
			 * parser reads what stands before it in the group or the argument,
			 * then names it -- wanting the list's `)` once an argument was read */
			sxi32 aArgAt[64];   /* where each open bracket's current element starts */
			sxi32 k,iFrom = -1,iMark = -1;
			const char *zTail = 0;
			nOpen = 0;
			for( k = 0 ; k < iLimit && iMark < 0 ; ++k ){
				const ph7_expr_node *pOpen = (nOpen > 0 && nOpen <= (sxi32)sizeof(aOpen))
					? apNode[aOpenAt[nOpen - 1]] : 0;
				if( apNode[k]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					if( nOpen < (sxi32)sizeof(aOpen) ){
						aOpenAt[nOpen] = k;
						aArgAt[nOpen] = k + 1;
					}
					nOpen++;
				}else if( apNode[k]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					nOpen--;
				}else if( pOpen == 0 || (pOpen->pStart->nType & PH7_TK_LPAREN) == 0 ){
					continue;
				}else if( pOpen->pOp == 0 ){
					if( (apNode[k]->pStart->nType & (PH7_TK_COMMA|PH7_TK_COLON))
					 && ExprFirstStrayMark(apNode,aOpenAt[nOpen - 1] + 1,k + 1,1) == k ){
						iFrom = aOpenAt[nOpen - 1] + 1;
						iMark = k;
					}
				}else if( pOpen->pOp->iOp == EXPR_OP_FUNC_CALL ){
					if( (apNode[k]->pStart->nType & PH7_TK_COMMA) && k == aArgAt[nOpen - 1] ){
						/* an argument that is nothing (`f( , $d`, `f(1, , $d`): php names
						 * its comma, wanting the list's `)` after an earlier comma */
						iFrom = k;
						iMark = k;
						zTail = ExprStrayWordTail(pGen,apNode[k]->pStart);
					}else if( apNode[k]->pStart->nType & PH7_TK_COMMA ){
						aArgAt[nOpen - 1] = k + 1;
					}else if( apNode[k]->pStart->nType & PH7_TK_COLON ){
						sxi32 iArg = aArgAt[nOpen - 1];
						int bLabel = iArg + 1 < k && (apNode[iArg]->pStart->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
							&& (apNode[iArg + 1]->pStart->nType & PH7_TK_COLON);
						if( k == iArg + 1 && (apNode[iArg]->pStart->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
							continue;   /* the named argument's own label */
						}
						if( bLabel ){
							iArg += 2;
						}
						if( ExprFirstStrayMark(apNode,iArg,k + 1,0) == k ){
							iFrom = iArg;
							iMark = k;
							zTail = k > iFrom ? "\")\"" : (bLabel ? 0 : ExprStrayWordTail(pGen,apNode[k]->pStart));
						}
					}
				}
			}
			if( iMark >= 0 ){
				const char *zSaveCloser = pGen->zClauseCloser;
				pGen->zClauseCloser = 0;
				rc = iMark > iFrom ? ExprMakeTree(&(*pGen),&apNode[iFrom],iMark - iFrom) : SXRET_OK;
				pGen->zClauseCloser = zSaveCloser;
				if( rc == SXRET_OK ){
					rc = PH7_GenSyntaxError(&(*pGen),apNode[iMark]->pStart,zTail);
				}
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( iAdj >= 0 ){
			rc = PH7_ExprProbeBodiesBefore(&(*pGen),apNode,iAdj);
			if( rc == SXRET_OK ){
				rc = PH7_GenSyntaxError(&(*pGen),apNode[iAdj]->pStart,zAdjTail);
			}
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		/* a body read before the end is php's to refuse first (`new class {
		 * function } ( ;`) */
		rc = PH7_ExprProbeBodiesBefore(&(*pGen),apNode,nNode);
		if( rc != SXRET_OK ){
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		{
			/* ...and so is a term refused before it (`f( 0 -> ;`: a number takes
			 * no member operator) */
			const char *zRefTail = 0;
			sxi32 iRef = ExprRefSourceRefusedBefore(&(*pGen),apNode,nNode,&zRefTail);
			if( iRef >= 0 && iRef < nNode && GenStateTokIsArrowOrDc(apNode[iRef]->pStart) ){
				rc = PH7_GenSyntaxError(&(*pGen),apNode[iRef]->pStart,ExprNoNodeTail(pGen,apNode[iRef]->pStart,1));
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		rc = PH7_GenSyntaxError(&(*pGen),0,pStop ? ExprNoNodeTail(pGen,pStop,(ExprTokenEndsOperand(&pStop[-1])
			   && !ExprYieldFromAt(pGen,&pStop[-1]))   /* `yield from` still wants its operand */
			|| ExprTokenIsPostfixStep(pGen,&pStop[-1])) : 0);
		if( rc != SXERR_ABORT ){
			rc = SXERR_SYNTAX;
		}
		return rc;
	}
	return SXRET_OK;
}
/*
 * Collect and assemble tokens holding a namespace path [i.e: namespace\to\const]
 * or a simple literal [i.e: PHP_EOL].
 */
static void ExprAssembleLiteral(SyToken **ppCur,SyToken *pEnd)
{
	SyToken *pIn = *ppCur;
	/* Jump the first literal seen */
	if( (pIn->nType & PH7_TK_NSSEP) == 0 ){
		pIn++;
	}
	for(;;){
		if(pIn < pEnd && (pIn->nType & PH7_TK_NSSEP) ){
			pIn++;
			if(pIn < pEnd && (pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
				pIn++;
			}
		}else{
			break;
		}
	}
	/* Synchronize pointers */
	*ppCur = pIn;
}
/*
 * Collect and assemble tokens holding annonymous functions/closure body.
 * When errors,PH7 take care of generating the appropriate error message.
 * Note on annonymous functions.
 *  According to the PHP language reference manual:
 *  Anonymous functions, also known as closures, allow the creation of functions
 *  which have no specified name. They are most useful as the value of callback
 *  parameters, but they have many other uses.
 *  Closures may also inherit variables from the parent scope. Any such variables
 *  must be declared in the function header. Inheriting variables from the parent
 *  scope is not the same as using global variables. Global variables exist in the global scope
 *  which is the same no matter what function is executing. The parent scope of a closure is the
 *  function in which the closure was declared (not necessarily the function it was called from).
 *
 * Some example:
 *  $greet = function($name)
 * {
 *   printf("Hello %s\r\n", $name);
 * };
 *  $greet('World');
 *  $greet('PHP');
 *
 * $double = function($a) {
 *   return $a * 2;
 * };
 * // This is our range of numbers
 * $numbers = range(1, 5);
 * // Use the Annonymous function as a callback here to
 * // double the size of each element in our
 * // range
 * $new_numbers = array_map($double, $numbers);
 * print implode(' ', $new_numbers);
 */
/*
 * Skip an optional return-type declaration at *ppIn:
 *     ':' [?] atom ( ('|' | '&') [?] atom )*
 * where atom is ['\']Name('\'Name)* or a parenthesized DNF group '(A&B)'.
 * Shared by the anonymous-function positions php allows a return type in —
 * after the parameter list, after the `use (...)` clause (php 7.1+
 * `function (...) use (...) : int {`) — and by arrow functions. This is
 * boundary scanning only; GenStateParseUnionTypeDecl (compile.c) does the
 * authoritative type parse, so this must accept every shape it does
 * (unions, 8.1 intersections, 8.2 DNF).
 */
static void ExprSkipReturnTypeEx(SyToken **ppIn,SyToken *pEnd,SyToken **ppBad,const char **pzWant);
static void ExprSkipReturnType(SyToken **ppIn,SyToken *pEnd)
{
	ExprSkipReturnTypeEx(ppIn,pEnd,0,0);
}
/*
 * ...and, with ppBad, the token a DNF group that never closes stands on wrong
 * (`: ( A {`): php's parser stops on it, wanting a class name after the `(` or an
 * `&`, and after one the `&` -- or the `)` once two were read. *ppBad stays 0 when
 * the type has no such group.
 */
static void ExprSkipReturnTypeEx(SyToken **ppIn,SyToken *pEnd,SyToken **ppBad,const char **pzWant)
{
	SyToken *pIn = *ppIn;
	if( ppBad ){
		*ppBad = 0;
		*pzWant = 0;
	}
	if( pIn < pEnd && (pIn->nType & PH7_TK_COLON) ){
		pIn++; /* Skip ':' */
		for(;;){
			int bNullable = 0;
			/* Optional '?' nullable prefix */
			if( pIn < pEnd && (pIn->nType & PH7_TK_OP) && pIn->sData.nByte == 1 && pIn->sData.zString[0] == '?' ){
				pIn++;
				bNullable = 1;
			}
			if( pIn < pEnd && (pIn->nType & PH7_TK_LPAREN) && !bNullable ){
				/* (a group takes no `?`: `?(A&B)` is php's error at the `(`) */
				/* Parenthesized DNF group '(A&B)' */
				SyToken *pGroup = &pIn[1];
				pIn++;
				PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_LPAREN/*'('*/,PH7_TK_RPAREN/*')'*/,&pIn);
				if( pIn < pEnd ){
					pIn++; /* ')' */
				}else if( ppBad ){
					SyToken *p = pGroup;
					int bName = 0,nName = 0;
					while( p < pEnd ){
						if( !bName && ( (p->nType & PH7_TK_NSSEP)
						   || ((p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && (p->nType & PH7_TK_OP) == 0) ) ){
							if( p->nType & PH7_TK_NSSEP ){ p++; }
							if( p < pEnd && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){ p++; }
							while( p + 1 < pEnd && (p->nType & PH7_TK_NSSEP) && (p[1].nType & PH7_TK_ID) ){
								p += 2;
							}
							bName = 1;
							nName++;
						}else if( bName && (p->nType & PH7_TK_AMPER) ){
							bName = 0;
							p++;
						}else{
							*ppBad = p;
							*pzWant = !bName ? 0 : nName >= 2 ? "token \"&\" or \")\"" : "token \"&\"";
							break;
						}
					}
				}
			}else if( pIn < pEnd
			 && ((pIn->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) || (pIn->nType & PH7_TK_NSSEP))
			 && (pIn->nType & PH7_TK_OP) == 0   /* (nor does a word operator: `: new ? int`) */
			 && !PH7_TokIsEnumKeyword(pIn,pEnd)  /* (nor php's T_ENUM: `: enum int`) */
			 && !( pIn->sData.nByte == sizeof("readonly")-1   /* (nor its T_READONLY) */
			    && SyStrnicmp(pIn->sData.zString,"readonly",sizeof("readonly")-1) == 0
			    && !(&pIn[1] < pEnd && (pIn[1].nType & PH7_TK_NSSEP)) )
			 && !( (pIn->nType & PH7_TK_KEYWORD) && PH7_ReservedWordKind(pIn) != PH7_RSV_NONE
			    && PH7_ReservedWordKind(pIn) != PH7_RSV_STATIC
			    && !(pIn->sData.nByte == sizeof("array")-1 && SyStrnicmp(pIn->sData.zString,"array",sizeof("array")-1) == 0) ) ){
				/* ['\']Name('\'Name)* -- a reserved word names no type (`: ? function`) */
				if( pIn->nType & PH7_TK_NSSEP ){ pIn++; }
				if( pIn < pEnd && (pIn->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) ){
					pIn++;
					while( pIn + 1 < pEnd && (pIn->nType & PH7_TK_NSSEP) && (pIn[1].nType & PH7_TK_ID) ){
						pIn += 2;
					}
				}
			}else{
				/* Malformed type — stop; the caller diagnoses the next token. */
				break;
			}
			/* A '|' (union) or single '&' (intersection) continues the type. */
			if( pIn < pEnd
			 && (((pIn->nType & PH7_TK_OP) && pIn->sData.nByte == 1 && pIn->sData.zString[0] == '|')
			  || (pIn->nType & PH7_TK_AMPER)) ){
				pIn++;
				continue;
			}
			break;
		}
	}
	*ppIn = pIn;
}
/*
 * Did the closure's parameter list at pParams (its `(` just before) refuse on
 * a parse-only read? php's parser reads it before what comes after its `)`.
 */
static int ExprClosureParamsFail(ph7_gen_state *pGen,SyToken *pParams,SyToken *pEnd)
{
	SyToken *pSaveIn = pGen->pIn,*pClose = 0;
	int bFailed;
	PH7_DelimitNestedTokens(pParams,pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
	pGen->pIn = pParams;
	bFailed = pClose < pEnd && GenStateParamsReadFail(pGen,pClose);
	pGen->pIn = pSaveIn;
	return bFailed;
}
static sxi32 ExprAssembleAnnon(ph7_gen_state *pGen,SyToken **ppCur,SyToken *pEnd)
{
	SyToken *pIn = *ppCur;
	SyToken *pParams;
	sxi32 rc;
	if( (pIn->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pIn->pUserData) == PH7_TKWRD_FUNCTION
	 && pGen->pTokenSet && &pIn[-2] >= (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && ( ((pIn[-1].nType & PH7_TK_OP) && pIn[-1].sData.nByte == 2
	       && SyMemcmp(pIn[-1].sData.zString,"=&",2) == 0)   /* the assignment's `= &`, joined */
	   || ( (pIn[-1].nType & PH7_TK_AMPER)
	     && ( (pIn[-2].nType & (PH7_TK_EQUAL|PH7_TK_ARRAY_OP|PH7_TK_OSB|PH7_TK_COMMA))
	       || ((pIn[-2].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pIn[-2].pUserData) == PH7_TKWRD_AS) ) ) ) ){
		/* `$g = & function (`: a reference takes a variable, and php names the
		 * word before the closure's own grammar is read */
		rc = PH7_GenSyntaxError(&(*pGen),pIn,0);
		if( rc != SXERR_ABORT ){
			rc = SXERR_SYNTAX;
		}
		goto Synchronize;
	}
	/* Jump the leading keyword. The caller may hand us either `function (...)` or
	 * `static function (...)`, so a 'function' keyword still sitting here belongs to
	 * the static form and is jumped too. An IDENTIFIER, on the other hand, is not a
	 * name to skip over — a closure is anonymous, so that is precisely the syntax
	 * error php reports ("unexpected identifier, expecting \"(\"") . */
	pIn++;
	if( pIn < pEnd && (pIn->nType & PH7_TK_KEYWORD)
		&& SX_PTR_TO_INT(pIn->pUserData) == PH7_TKWRD_FUNCTION ){
		pIn++;
	}
	/* `function &(…) {…}` returns by reference, exactly as the named form does, and
	 * the `&` sits in the same place. The node assembler is what has to step over
	 * it (PH7_CompileAnnonFunc reads it again for the flag); leaving it here made
	 * every by-ref closure `syntax error, unexpected token "&", expecting "("`. */
	if( pIn < pEnd && (pIn->nType & PH7_TK_AMPER) ){
		pIn++;
	}
	if( pIn >= pEnd || (pIn->nType & PH7_TK_LPAREN) == 0 ){
		/* Syntax error */
		rc = PH7_GenSyntaxError(&(*pGen),pIn < pEnd ? pIn : 0,"\"(\"");
		if( rc != SXERR_ABORT ){
			rc = SXERR_SYNTAX;
		}
		goto Synchronize;
	}
	pIn++; /* Jump the leading parenthesis '(' */
	pParams = pIn;
	PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_LPAREN/*'('*/,PH7_TK_RPAREN/*')'*/,&pIn);
	if( pIn >= pEnd && pEnd >= pGen->pEnd ){
		/* The FILE ended in the parameter list: their own parse error comes
		 * first (GenStateParamsRanOutFail), else the unclosed bracket below */
		char cOpen;
		sxu32 nOpenLine;
		SyToken *pSaveIn = pGen->pIn;
		int bFailed = 0;
		if( PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine) ){
			pGen->pIn = pParams;
			bFailed = GenStateParamsRanOutFail(pGen);
			pGen->pIn = pSaveIn;
		}
		if( bFailed ){
			rc = SXERR_SYNTAX;
			goto Synchronize;
		}
	}else if( pIn < pEnd && PH7_ExprSpanCrossesBrackets(&pParams[-1],pIn) ){
		/* ...as they do when the `)` that closed them crosses a bracket opened
		 * inside (`function ( $y use ( & $y ) { return )`), as for a named
		 * function's */
		SyToken *pSaveIn = pGen->pIn;
		int bFailed;
		pGen->pIn = pParams;
		bFailed = GenStateParamsRanOutFail(pGen);
		pGen->pIn = pSaveIn;
		if( bFailed ){
			rc = SXERR_SYNTAX;
			goto Synchronize;
		}
	}
	if( pIn >= pEnd || &pIn[1] >= pEnd ){
		/* Two different failures used to share this arm and both claimed the body was
		 * missing. They are distinguishable: the delimiter search leaves pIn ON the
		 * ')' when it found one, and AT pEnd when it did not.
		 *   pIn >= pEnd      the parameter list never closed (`function($x {`)
		 *                    -> php expects ')'
		 *   &pIn[1] >= pEnd  ')' closed it but nothing follows -> php expects '{'
		 * php names the token that actually comes next, which lives just past the
		 * expression slice, still in the raw stream. */
		SyToken *pBad = pEnd < pGen->pEnd ? pEnd : 0;
		if( pIn >= pEnd ){
			/* (the parameters read first: `function ( ; )` wants a variable) */
			SyToken *pSaveIn = pGen->pIn;
			int bFailed;
			pGen->pIn = pParams;
			bFailed = GenStateParamsRanOutFail(pGen);
			pGen->pIn = pSaveIn;
			if( bFailed ){
				rc = SXERR_SYNTAX;
				goto Synchronize;
			}
		}else if( ExprClosureParamsFail(pGen,pParams,pEnd) ){
			/* (...and those a `)` closed: `function ( 1 ) ;` names the 1) */
			rc = SXERR_SYNTAX;
			goto Synchronize;
		}
		rc = PH7_GenSyntaxError(&(*pGen),pBad,pIn >= pEnd ? "\")\"" : "\"{\"");
		if( rc != SXERR_ABORT ){
			rc = SXERR_SYNTAX;
		}
		goto Synchronize;
	}
	pIn++; /* Jump the trailing parenthesis */
	/* Skip optional return type declaration (legacy pre-use position) */
	{
		SyToken *pBadType;
		const char *zTypeWant;
		ExprSkipReturnTypeEx(&pIn,pEnd,&pBadType,&zTypeWant);
		if( pBadType ){
			/* (the parameters were read first) */
			if( !ExprClosureParamsFail(pGen,pParams,pEnd) ){
				rc = PH7_GenSyntaxError(&(*pGen),pBadType,zTypeWant);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			rc = SXERR_SYNTAX;
			goto Synchronize;
		}
	}
	if( pIn < pEnd && (pIn->nType & PH7_TK_KEYWORD) ){
		sxu32 nKey = SX_PTR_TO_INT(pIn->pUserData);
		/* Check if we are dealing with a closure */
		if( nKey == PH7_TKWRD_USE ){
			pIn++; /* Jump the 'use' keyword */
			if( (pIn >= pEnd || (pIn->nType & PH7_TK_LPAREN) == 0) && ExprClosureParamsFail(pGen,pParams,pEnd) ){
				/* (the parameters were read first: `function ( , ) use $c`) */
				rc = SXERR_SYNTAX;
				goto Synchronize;
			}
			if( pIn >= pEnd || (pIn->nType & PH7_TK_LPAREN) == 0 ){
				/* Syntax error */
				rc = PH7_GenSyntaxError(&(*pGen),pIn < pEnd ? pIn : 0,"\"(\"");
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				goto Synchronize;
			}
			pIn++; /* Jump the leading parenthesis '(' */
			/* A use-list is only `[&] $var` items separated by commas. php's parser
			 * has no nested structure to balance here, so the first token that is not
			 * part of that grammar is the one it names -- `use ($x {` reports the '{',
			 * not a run to the ')'. PH7_DelimitNestedTokens would instead treat '{' as
			 * an open bracket and scan past it, so scan the list explicitly and stop at
			 * the first foreign token. */
			{
				SyToken *pUse = pIn;
				int bClosed = 0;
				/* What php wanted where it stopped: a variable or `&` before the first
				 * entry, a variable after an `&`, and `)` after an entry or a comma
				 * (a trailing comma is allowed) -- the `)` itself where the list ends
				 * empty or on an `&`. */
				int iAt = 0, bAmp = 0;
				const char *zWant = "\")\"";
				while( pUse < pEnd ){
					if( pUse->nType & PH7_TK_RPAREN ){
						/* (named before anything after it: `use ( & ) $y {`) */
						if( bAmp || iAt == 0 ){
							zWant = bAmp ? "variable" : "variable or \"&\" or token \"&\"";
							break;
						}
						bClosed = 1;
						break;
					}
					if( iAt == 2 ){
						if( pUse->nType & PH7_TK_COMMA ){ iAt = 1; pUse++; continue; }
						break;
					}
					if( (pUse->nType & PH7_TK_AMPER) && !bAmp ){ bAmp = 1; pUse++; continue; }
					if( (pUse->nType & PH7_TK_DOLLAR) && &pUse[1] < pEnd
					 && (pUse[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
						pUse += 2;
						iAt = 2;
						bAmp = 0;
						continue;
					}
					zWant = bAmp ? "variable" : (iAt == 0 ? "variable or \"&\" or token \"&\"" : "\")\"");
					break; /* foreign token: php names this one */
				}
				if( !bClosed ){
					/* php names the offending token and what it expected there; if the
					 * list simply ran off the end of the slice, that token sits just
					 * past it, and what was wanted is the list's state there (`use ( &
					 * ;` a variable) */
					SyToken *pBad = pUse < pEnd ? pUse : (pEnd < pGen->pEnd ? pEnd : 0);
					if( ExprClosureParamsFail(pGen,pParams,pEnd) ){
						/* (the parameters were read first: `function ( , ) use ( 1 )`) */
						rc = SXERR_SYNTAX;
						goto Synchronize;
					}
					if( pUse >= pEnd ){
						zWant = bAmp ? "variable" : (iAt == 0 ? "variable or \"&\" or token \"&\"" : "\")\"");
					}
					rc = PH7_GenSyntaxError(&(*pGen),pBad,zWant);
					if( rc != SXERR_ABORT ){
						rc = SXERR_SYNTAX;
					}
					goto Synchronize;
				}
				pIn = pUse; /* on the ')' */
			}
			if( &pIn[1] >= pEnd ){
				/* `use (...)` closed but nothing follows: the body '{' is missing. */
				SyToken *pBad = pEnd < pGen->pEnd ? pEnd : 0;
				if( ExprClosureParamsFail(pGen,pParams,pEnd) ){
					rc = SXERR_SYNTAX;
					goto Synchronize;
				}
				rc = PH7_GenSyntaxError(&(*pGen),pBad,"\"{\"");
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				goto Synchronize;
			}
			pIn++;
			/* php 7.1+: the return type may also follow the use clause —
			 * `function (...) use (...) : int {` */
			{
				SyToken *pBadType;
				const char *zTypeWant;
				ExprSkipReturnTypeEx(&pIn,pEnd,&pBadType,&zTypeWant);
				if( pBadType ){
					if( !ExprClosureParamsFail(pGen,pParams,pEnd) ){
						rc = PH7_GenSyntaxError(&(*pGen),pBadType,zTypeWant);
						if( rc == SXERR_ABORT ){
							return SXERR_ABORT;
						}
					}
					rc = SXERR_SYNTAX;
					goto Synchronize;
				}
			}
		}else{
			goto NoBody;
		}
	}else if( pIn < pEnd && (pIn->nType & PH7_TK_OCB) == 0 ){
NoBody:
		{
			/* What stands after the parameter list is no `use` and no body: the
			 * parameters were read first (`function ( use ) (`, the `use` named) */
			if( ExprClosureParamsFail(pGen,pParams,pEnd) ){
				rc = SXERR_SYNTAX;
				goto Synchronize;
			}
		}
		if( pIn < pEnd && (pIn->nType & PH7_TK_KEYWORD) ){
			/* Syntax error (right after a return type's `:`, `?`, `|` or `&` the
			 * type is what was owed, and php names the word wanting nothing) */
			rc = PH7_GenSyntaxError(&(*pGen),pIn,( (pIn[-1].nType & (PH7_TK_COLON|PH7_TK_AMPER))
				|| (pIn[-1].sData.nByte == 1 && (pIn[-1].sData.zString[0] == '?' || pIn[-1].sData.zString[0] == '|')) )
				? 0 : "\"{\"");
			if( rc != SXERR_ABORT ){
				rc = SXERR_SYNTAX;
			}
			goto Synchronize;
		}
	}
	/* The pIn < pEnd guard matters: the post-use return-type skip above can
	 * legitimately consume up to pEnd on truncated source (EOF right after
	 * the type), and pEnd is one past the last token. */
	if( pIn < pEnd && (pIn->nType & PH7_TK_OCB) /*'{'*/ ){
		pIn++; /* Jump the leading curly '{' */
		PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_OCB/*'{'*/,PH7_TK_CCB/*'}'*/,&pIn);
		if( pIn < pEnd ){
			pIn++;
		}
	}else{
		/* Syntax error. The closure's token range stops at the expression end, so on
		 * `$f = function() ;` the '{' is missing and pIn has already reached pEnd —
		 * php names the token that actually follows (the ';'), which is still in the
		 * raw stream just past our slice. Peek at it rather than claiming EOF. */
		SyToken *pBad = pIn < pEnd ? pIn : (pEnd < pGen->pEnd ? pEnd : 0);
		if( ExprClosureParamsFail(pGen,pParams,pEnd) ){
			/* (the parameters were read first: `function ( $a int ) : ,`) */
			rc = SXERR_SYNTAX;
			goto Synchronize;
		}
		/* ...right after a return type's `:` (or its `?`, `|`, `&`) the TYPE is what
		 * is missing (`function () : : int {}`), and php names the token wanting nothing */
		{
			const SyToken *pLast = pBad ? &pBad[-1] : &pEnd[-1];
			rc = PH7_GenSyntaxError(&(*pGen),pBad,
				pLast >= (SyToken *)SySetBasePtr(pGen->pTokenSet) && pLast >= pParams
				 && ( (pLast->nType & PH7_TK_COLON)
				   || (pLast->sData.nByte == 1 && (pLast->sData.zString[0] == '?' || pLast->sData.zString[0] == '|'
				                                || pLast->sData.zString[0] == '&')) )
					? 0 : "\"{\"");
		}
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	rc = SXRET_OK;
Synchronize:
	/* Synchronize pointers */
	*ppCur = pIn;
	return rc;
}
/*
 * Assemble an anonymous-class token range (PHP 7.0):
 *   class [ ( args ) ] [ extends Name ] [ implements N1, N2 … ] { body }
 * On entry *ppCur points at the 'class' keyword. On exit *ppCur points just past
 * the closing '}', so the whole construct becomes a single 'new' operand and the
 * expression tree-builder never sees the inner braces/keywords. The header and
 * body are re-parsed precisely later by GenStateCompileClassEx — here we only
 * delimit the span (mirroring ExprAssembleAnnon for closures).
 */
/* TRUE when the token before pTok is the `new` operator (`new class …`). */
static int ExprTokenFollowsNew(ph7_gen_state *pGen,SyToken *pTok)
{
	SyToken *pPrev;
	if( pGen->pTokenSet == 0 || pTok <= (SyToken *)SySetBasePtr(pGen->pTokenSet) ){
		return 0;
	}
	pPrev = &pTok[-1];
	return pPrev->sData.nByte == sizeof("new")-1
		&& SyStrnicmp(pPrev->sData.zString,"new",sizeof("new")-1) == 0
		&& (pPrev->nType & PH7_TK_OP) != 0;
}
static sxi32 ExprAssembleAnnonClass(ph7_gen_state *pGen,SyToken **ppCur,SyToken *pEnd)
{
	SyToken *pIn = *ppCur;
	sxu32 nLine = pIn->nLine;
	sxi32 rc;
	if( GenStateIsReadonly(pIn) ){
		pIn++; /* `new readonly class …` (PHP 8.3): step over the modifier */
	}
	pIn++; /* Jump the 'class' keyword */
	/* Optional constructor argument list */
	if( pIn < pEnd && (pIn->nType & PH7_TK_LPAREN) ){
		SyToken *pArgs = &pIn[1];
		pIn++; /* Jump '(' */
		/* `new class ( ( ) extends P {`: an argument php's parser refuses before a
		 * crossed closer its scanner would */
		rc = PH7_GenProbeBeforeCrossedCloser(&(*pGen),pIn,pEnd,PH7_PROBE_SPLIT_COMMA,"\")\"");
		if( rc != SXRET_OK ){
			*ppCur = pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_LPAREN/*'('*/,PH7_TK_RPAREN/*')'*/,&pIn);
		if( pIn < pEnd ){
			if( pIn > pArgs ){
				/* ...and is read before the header after it is judged
				 * (`new class ( extends ) 1 P {` is the `)`, wanting the label's `:`) */
				rc = PH7_GenProbeListElements(&(*pGen),pArgs,pIn,PH7_PROBE_SPLIT_COMMA|PH7_PROBE_LABELS,"\")\"");
				if( rc != SXRET_OK ){
					*ppCur = pIn;
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			pIn++; /* Jump ')' */
		}else{
			/* The argument list never closes: php's parser reads it as one and
			 * stops on the class header's `extends`/`implements` or the body's `{`
			 * after an argument, wanting the list's `)` (`new class (1 extends P`) */
			SyToken *pScan;
			sxi32 iDepth = 0;
			for( pScan = pArgs ; pScan < pEnd ; pScan++ ){
				if( pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB) ){
					iDepth++;
				}else if( pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB) ){
					iDepth--;
				}else if( iDepth == 0
				 && ( (pScan->nType & PH7_TK_OCB)
				   || ( (pScan->nType & PH7_TK_KEYWORD)
				     && ( SX_PTR_TO_INT(pScan->pUserData) == PH7_TKWRD_EXTENDS
				       || SX_PTR_TO_INT(pScan->pUserData) == PH7_TKWRD_IMPLEMENTS ) ) ) ){
					if( pScan > pArgs ){
						/* (what the arguments before it hold is read first: `( 1 int
						 * extends` is the `int`) */
						rc = PH7_GenProbeListElements(&(*pGen),pArgs,pScan,PH7_PROBE_SPLIT_COMMA,"\")\"");
						if( rc != SXRET_OK ){
							*ppCur = pScan;
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
					}
					if( pScan > pArgs && ExprTokenEndsOperand(&pScan[-1]) ){
						rc = PH7_GenSyntaxError(&(*pGen),pScan,"\")\"");
						*ppCur = pScan;
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					if( (pScan->nType & PH7_TK_KEYWORD) && &pScan[1] < pEnd
					 && (pScan == pArgs || (pScan[-1].nType & PH7_TK_COMMA))
					 && (pScan[1].nType & PH7_TK_COLON) == 0 ){
						/* ...where an argument starts, the word is a named argument's
						 * label (`new class (extends P`), and its `:` is wanted next */
						rc = PH7_GenSyntaxError(&(*pGen),&pScan[1],"\":\"");
						*ppCur = pScan;
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					break;
				}
			}
			if( pScan >= pEnd ){
				/* ...or on the statement's end (`new class ( 1 ;`): the list's own
				 * walk names that, with what its innermost bracket wanted */
				rc = pEnd == pArgs
					? PH7_GenSyntaxError(&(*pGen),PH7_ExprTokenInStream(pGen,pEnd),0)   /* `new class ( ;` */
					: ExprUnterminatedList(&(*pGen),&pArgs[-1]);
				*ppCur = pEnd;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
	}
	if( pIn <= pEnd && PH7_GenAnonClassHeaderFails(&(*pGen),&pIn[-1],pEnd,&rc) ){
		/* The header, its `extends` and `implements` lists, is not followed by
		 * the body's `{` (`new class (int) {}`, `new class extends {}`) */
		*ppCur = pIn;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	/* Optional 'extends Base' / 'implements I1, I2 …': skip up to the body '{'
	 * (no braces appear between ')' and the class body). */
	while( pIn < pEnd && (pIn->nType & PH7_TK_OCB/*'{'*/) == 0 ){
		pIn++;
	}
	if( pIn >= pEnd || (pIn->nType & PH7_TK_OCB) == 0 ){
		/* Syntax error: missing class body */
		rc = PH7_GenCompileError(&(*pGen),E_PARSE,nLine,
			"Syntax error while declaring anonymous class, missing '{'");
		if( rc != SXERR_ABORT ){
			rc = SXERR_SYNTAX;
		}
		*ppCur = pIn;
		return rc;
	}
	pIn++; /* Jump the leading '{' */
	PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_OCB/*'{'*/,PH7_TK_CCB/*'}'*/,&pIn);
	if( pIn < pEnd ){
		pIn++; /* Jump the trailing '}' */
	}
	*ppCur = pIn;
	return SXRET_OK;
}
/*
 * TRUE when the name token pName is written against the `$` before it (`$x`, the
 * `x`), which is the only way php's scanner makes a variable of it. The two are
 * separate tokens here, so the gap -- whitespace or a comment -- is read off the
 * source bytes they point into.
 */
PH7_PRIVATE int PH7_TokenFollowsDollar(SyToken *pName)
{
	SyToken *pDollar = &pName[-1];
	return (pDollar->nType & PH7_TK_DOLLAR)
		&& pDollar->sData.zString + pDollar->sData.nByte == pName->sData.zString;
}
/*
 * TRUE when a KEYWORD token actually OPENS an arrow function.
 *
 * `fn` is reserved, but it only ever introduces `[static] fn[&](…) => expr`.
 * Everywhere php expects a NAME the same word is an ordinary identifier: `$fn`
 * (the lexer emits '$' plus the keyword, so the keyword IS the variable name),
 * `$fn(…)` calling that variable, `C::fn`, `$o->fn`, `\A\fn`, and the `fn:`
 * named-argument label. Every raw-token lookahead that steps over an arrow
 * function has to make that distinction or it swallows a plain name and loses
 * the '=>' that follows it (`[$fn => 1]` became `syntax error, unexpected token
 * "=>"`).
 *
 * The test is POSITIONAL, never "is it well formed": a malformed `fn` (`fn $x
 * => $x`, or a bare `fn` used as a key) must still reach the arrow parser,
 * which is what reports php's `expecting "("`. Two name positions:
 *   - member/variable/namespace: '$', '->', '?->', '::' or '\' immediately
 *     before the word;
 *   - a named-argument LABEL: a bare `fn` directly before ':' (`static fn:`
 *     and `fn&:` cannot be labels, so they stay the arrow parser's business).
 *     The argument list is re-parsed from the argument's own first token, so
 *     there is no '(' to look back at — the label test cannot be scoped to
 *     call context, and the degenerate `true ? fn : 0` (only reachable through
 *     define('fn',…), which php itself cannot parse) is accepted as a
 *     constant instead of rejected. A recorded divergence; rejecting it
 *     would cost the real `f(fn: 1)` spelling.
 * pStart bounds the look-back; pTok may point at `static`, which must then be
 * followed by `fn`.
 */
PH7_PRIVATE int PH7_TokenOpensArrowFunc(SyToken *pStart,SyToken *pTok,SyToken *pEnd)
{
	int bStatic = FALSE;
	if( pTok >= pEnd || (pTok->nType & PH7_TK_KEYWORD) == 0 ){
		return FALSE;
	}
	if( pTok > pStart ){
		SyToken *pPrev = &pTok[-1];
		if( pPrev->nType & (PH7_TK_DOLLAR|PH7_TK_NSSEP) ){
			return FALSE; /* $fn / \A\fn — the keyword IS the name */
		}
		if( (pPrev->nType & PH7_TK_OP) && pPrev->pUserData ){
			const ph7_expr_op *pOp = (const ph7_expr_op *)pPrev->pUserData;
			if( pOp->iOp == EXPR_OP_ARROW || pOp->iOp == EXPR_OP_NULLSAFE_ARROW
			 || pOp->iOp == EXPR_OP_DC ){
				return FALSE; /* $o->fn, $o?->fn, C::fn — a member name */
			}
		}
	}
	if( SX_PTR_TO_INT(pTok->pUserData) == PH7_TKWRD_STATIC ){
		bStatic = TRUE;
		pTok++;
		if( pTok >= pEnd || (pTok->nType & PH7_TK_KEYWORD) == 0 ){
			return FALSE;
		}
	}
	if( SX_PTR_TO_INT(pTok->pUserData) != PH7_TKWRD_FN ){
		return FALSE;
	}
	if( !bStatic && &pTok[1] < pEnd && (pTok[1].nType & PH7_TK_COLON) ){
		return FALSE; /* f(fn: 1) — a named-argument label */
	}
	return TRUE;
}
/*
 * Step over an arrow function's HEAD, `fn [&] ( params ) [: [?] type]` and the
 * `=>` after it, from the `fn` keyword at *ppIn. Boundary scanning only: a
 * malformed head stops at the first token that does not fit, and the compile
 * pass (PH7_CompileArrowFunc) reports php's error for it. Shared by the arrow
 * assembler for its own head and for every arrow nested in its body.
 */
static void ExprSkipArrowHead(SyToken **ppIn,SyToken *pEnd)
{
	SyToken *pIn = *ppIn;
	pIn++; /* Jump 'fn' */
	/* Optional '&' for return-by-reference */
	if( pIn < pEnd && (pIn->nType & PH7_TK_AMPER) ){
		pIn++;
	}
	if( pIn < pEnd && (pIn->nType & PH7_TK_LPAREN) ){
		pIn++; /* '(' */
		PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pIn);
		if( pIn < pEnd ){
			pIn++; /* ')' */
		}
	}
	/* Optional return type — shared skipper (unions/intersections/DNF) */
	ExprSkipReturnType(&pIn,pEnd);
	/* Consume '=>' if present; the compile pass diagnoses absence */
	if( pIn < pEnd && (pIn->nType & PH7_TK_ARRAY_OP) ){
		pIn++;
	}
	*ppIn = pIn;
}
/*
 * Assemble a PHP 7.4 arrow function token range:
 *    [static] fn [&] ( params ) [: [?] type] => expression
 * On entry *ppCur points at 'static' or 'fn'. On exit *ppCur points just
 * past the body expression — the body ends at the first top-level comma,
 * semicolon, or unbalanced closing delimiter.
 */
static sxi32 ExprAssembleArrowFunc(ph7_gen_state *pGen,SyToken **ppCur,SyToken *pEnd)
{
	SyToken *pIn = *ppCur;
	SyToken *pBody;  /* first token of the body: bounds the nested-arrow look-back */
	sxu32 nLine;
	sxi32 rc;
	int iNest;
	int iTern;   /* ternary '?'s opened inside the body and not yet closed */
	nLine = pIn->nLine;
	/* Optional 'static' prefix */
	if( pIn < pEnd && (pIn->nType & PH7_TK_KEYWORD)
		&& SX_PTR_TO_INT(pIn->pUserData) == PH7_TKWRD_STATIC ){
		pIn++;
	}
	/* Expect 'fn' (dispatch in ExprExtractNode guarantees this) */
	if( pIn >= pEnd || (pIn->nType & PH7_TK_KEYWORD) == 0
		|| SX_PTR_TO_INT(pIn->pUserData) != PH7_TKWRD_FN ){
		rc = SXERR_SYNTAX;
		goto Synchronize;
	}
	SXUNUSED(nLine);
	{
		/* A parameter list whose `)` crosses a bracket opened inside it (`fn ( $y
		 * use ( & $y ) { return )`): php's parser stops on its parameters first,
		 * as for a closure's */
		SyToken *pParen = &pIn[1];
		if( pParen < pEnd && (pParen->nType & PH7_TK_AMPER) ){
			pParen++;
		}
		if( pParen < pEnd && (pParen->nType & PH7_TK_LPAREN) ){
			SyToken *pClose;
			PH7_DelimitNestedTokens(&pParen[1],pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
			if( pClose < pEnd && PH7_ExprSpanCrossesBrackets(pParen,pClose) ){
				SyToken *pSaveIn = pGen->pIn;
				int bFailed;
				pGen->pIn = &pParen[1];
				bFailed = GenStateParamsRanOutFail(pGen);
				pGen->pIn = pSaveIn;
				if( bFailed ){
					rc = SXERR_SYNTAX;
					goto Synchronize;
				}
			}
		}
	}
	/* The compile phase (PH7_CompileArrowFunc) performs the authoritative
	 * structural validation and emits PHP-compatible parse errors. Here we
	 * just scan token boundaries so the expression node's pEnd covers the
	 * whole `[static] fn(...) [:T] => body` range, even if malformed. */
	ExprSkipArrowHead(&pIn,pEnd);
	pBody = pIn;
	/* Scan body until first top-level ',' ';' ')' ']' '}' -- or a ':' that belongs
	 * to an enclosing TERNARY. php's grammar ends an arrow body there, which is
	 * what makes `$c ? fn($v) => a : fn($v) => b` legal: the first body stops at
	 * the `:` and the second is the false branch. Without the rule the body ran on
	 * and swallowed `: fn($v) => b`, and the statement's `;` was `unexpected token
	 * ";"` -- symfony/config and symfony/var-exporter both write that shape.
	 * A ternary opened INSIDE the body owns its own colon (`fn() => $a ? $b : $c`),
	 * so count them; `?:`, `??` and `?->` never reach the counter as a bare '?'
	 * (the first is two tokens whose colon pairs with its own '?', the other two
	 * are single tokens). */
	iNest = 0;
	iTern = 0;
	while( pIn < pEnd ){
		if( iNest == 0 && (pIn->nType &
			(PH7_TK_COMMA|PH7_TK_SEMI|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ){
			break;
		}
		if( (pIn->nType & PH7_TK_KEYWORD) && PH7_TokenOpensArrowFunc(pBody,pIn,pEnd) ){
			/* A NESTED arrow function: its body is the tail of this one, so the
			 * scan simply continues into it -- but its HEAD must be stepped over
			 * as a unit. Left to the loop, the colon of its return type read as
			 * an enclosing ternary's and ended the outer body right there, so
			 * `fn($t) => fn($v): string => $v` (doctrine/orm's DQL cookbook) was
			 * `unexpected token "=>"`, and a `?` in `fn($v): ?string` would have
			 * been counted as a ternary. */
			if( SX_PTR_TO_INT(pIn->pUserData) == PH7_TKWRD_STATIC ){
				pIn++; /* `static fn`: the head skipper starts at `fn` */
			}
			ExprSkipArrowHead(&pIn,pEnd);
			continue;
		}
		if( iNest == 0 && (pIn->nType & PH7_TK_COLON) ){
			if( iTern < 1 ){
				break;     /* the colon of an enclosing '?': the body ends here */
			}
			iTern--;       /* ...or of a ternary this body opened itself */
		}else if( iNest == 0 && (pIn->nType & PH7_TK_OP)
			&& pIn->sData.nByte == 1 && pIn->sData.zString[0] == '?' ){
			iTern++;
		}
		if( pIn->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iNest++;
		}else if( pIn->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iNest--;
		}
		pIn++;
	}
	rc = SXRET_OK;
Synchronize:
	*ppCur = pIn;
	return rc;
}
/*
 * Scan token boundaries of a PHP 8.0 match expression:
 *     match '(' <subject> ')' '{' <arms> '}'
 * The compile pass (PH7_CompileMatch) performs authoritative validation
 * and emits PHP-compatible parse errors. Here we just advance past the
 * closing '}' so the expression node's pEnd covers the entire span.
 */
/*
 * A `list(...)`'s elements [pFrom,pUpTo) for their syntax alone, in order: each
 * key and target is an expression of its own, a key with no target after its
 * `=>` is php's error at what stands there, and a nested `list(...)` or a `&`
 * target is the list's own to judge when it compiles.
 */
static int ExprNestedListTail(SyToken *pList,SyToken *pPieceEnd,SyToken **ppTail,SyToken **ppClose)
{
	SyToken *pClose;
	PH7_DelimitNestedTokens(&pList[2],pPieceEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
	if( pClose >= pPieceEnd ){
		return 0;
	}
	*ppClose = pClose;
	/* the first token after the level's `)` inside the element, or the
	 * element's own end when that is a `=>` (the level as a key) */
	*ppTail = &pClose[1] < pPieceEnd ? &pClose[1]
		: ( (pPieceEnd->nType & PH7_TK_ARRAY_OP) ? pPieceEnd : 0 );
	return 1;
}
static sxi32 ExprProbeListTargets(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pUpTo,int bShort)
{
	SyToken *p,*pPiece = pFrom;
	SyToken *pTail = 0;   /* what follows a nested level inside its element */
	SyToken *pInnerClose = 0;   /* ...and that level's `)` */
	sxi32 nOpen = 0;
	int bKeyed = 0;   /* the element read so far had its `=>` */
	const char *zCloser = bShort ? "\"]\"" : "\")\"";   /* the list's own */
	sxi32 rc;
	for( p = pFrom ; p <= pUpTo ; p++ ){
		if( p < pUpTo && (p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) ){
			nOpen++;
			continue;
		}
		if( p < pUpTo && (p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ){
			nOpen--;
			continue;
		}
		if( p < pUpTo && (nOpen != 0 || (p->nType & (PH7_TK_COMMA|PH7_TK_ARRAY_OP)) == 0) ){
			continue;
		}
		if( p < pUpTo && (p->nType & PH7_TK_ARRAY_OP) && pPiece == p && !bKeyed ){
			/* `[ => , $b ]`: a `=>` with no key before it, wanting the closer */
			rc = PH7_GenSyntaxError(&(*pGen),p,zCloser);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( p < pUpTo && (p->nType & PH7_TK_ARRAY_OP) && &pPiece[1] < p && (pPiece->nType & PH7_TK_AMPER) ){
			/* `&$d =>`: a by-reference element is a variable to the end, and
			 * php's parser wanted it to go on -- key or value alike (`& 1` is no
			 * variable: its `1` is named first) */
			if( (pPiece[1].nType & (PH7_TK_DOLLAR|PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP
			                       |PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_OSB|PH7_TK_LPAREN)) == 0 ){
				rc = PH7_GenSyntaxError(&(*pGen),&pPiece[1],0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			rc = PH7_GenProbeExprSyntax(&(*pGen),&pPiece[1],p,zCloser);
			if( rc != SXRET_OK ){
				return rc;
			}
			rc = PH7_GenSyntaxError(&(*pGen),p,"\"->\" or \"?->\" or \"[\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( p < pUpTo && (p->nType & PH7_TK_ARRAY_OP) && bKeyed ){
			/* a second `=>` in one element (`"k" => $d =>`), once what stands
			 * before it has read */
			if( pPiece < p && !( (pPiece->nType & PH7_TK_AMPER)
			 || ((pPiece->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPiece->pUserData) == PH7_TKWRD_LIST) ) ){
				rc = PH7_GenProbeExprSyntax(&(*pGen),pPiece,p,zCloser);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			/* (right after the first, `"k" => =>` or `"k" => & =>`, no value has
			 * begun: nothing php could list is wanted) */
			rc = PH7_GenSyntaxError(&(*pGen),p,
				(pPiece < p && !(&pPiece[1] == p && (pPiece->nType & PH7_TK_AMPER))) ? zCloser : 0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( p < pUpTo ){
			bKeyed = (p->nType & PH7_TK_ARRAY_OP) != 0;
		}
		if( pPiece == p ){
			if( pPiece > pFrom && (pPiece[-1].nType & PH7_TK_ARRAY_OP) ){
				rc = PH7_GenSyntaxError(&(*pGen),p,0);   /* `"k" => )` */
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}else if( (pPiece->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPiece->pUserData) == PH7_TKWRD_LIST
		       && &pPiece[1] < p && (pPiece[1].nType & PH7_TK_LPAREN)
		       && ExprNestedListTail(pPiece,p,&pTail,&pInnerClose) ){
			/* a nested level is read first, for its own elements (`list ( , $b
			 * = )`), then what follows its `)`: tokens there (but an assignment
			 * to it) are php's error at the first, wanting this list's closer --
			 * and so is a `=>` making it a key */
			if( &pPiece[2] < pInnerClose ){
				rc = ExprProbeListTargets(&(*pGen),&pPiece[2],pInnerClose,0);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			if( pTail && !( (pTail->nType & PH7_TK_OP) && pTail->pUserData
			   && ((const ph7_expr_op *)pTail->pUserData)->iVmOp == PH7_OP_STORE ) ){
				rc = PH7_GenSyntaxError(&(*pGen),pTail,zCloser);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pTail && &pTail[1] == p ){
				/* `list ( , $b ) = )`: an assignment to the nested level with
				 * nothing after its `=` -- php names what stands there */
				rc = PH7_GenSyntaxError(&(*pGen),p,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pTail == 0 && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,p,zCloser,&rc) ){
				/* `list ( list ( $b ) #[A] )`: the group stands where the element
				 * ended */
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}else if( (pPiece->nType & PH7_TK_AMPER) && &pPiece[1] < p
		       && (pPiece[1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPiece[1].pUserData) == PH7_TKWRD_LIST ){
			/* `& list(...)`: a nested destructuring is no reference target */
			rc = PH7_GenSyntaxError(&(*pGen),&pPiece[1],0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}else if( (pPiece->nType & PH7_TK_AMPER) && &pPiece[1] < p && (pPiece[1].nType & PH7_TK_OSB) ){
			/* `& [ , $b ]`: an array literal is a reference target only once
			 * dereferenced -- php wants that after its `]` */
			SyToken *pClose;
			PH7_DelimitNestedTokens(&pPiece[2],p,PH7_TK_OSB,PH7_TK_CSB,&pClose);
			if( pClose < p && &pClose[1] == p ){
				rc = PH7_GenSyntaxError(&(*pGen),p,"\"->\" or \"?->\" or \"[\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}else if( bShort && (pPiece->nType & PH7_TK_OSB) ){
			/* a nested `[...]` target: a level of targets in turn, read for its
			 * own elements when its `]` ends the element (`[ [ $b 3 ] ] =`) */
			SyToken *pClose;
			PH7_DelimitNestedTokens(&pPiece[1],p,PH7_TK_OSB,PH7_TK_CSB,&pClose);
			if( pClose < p && &pClose[1] == p && &pPiece[1] < pClose ){
				rc = ExprProbeListTargets(&(*pGen),&pPiece[1],pClose,1);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
		}else if( !( (pPiece->nType & PH7_TK_AMPER)
		          || ((pPiece->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPiece->pUserData) == PH7_TKWRD_LIST) ) ){
			rc = PH7_GenProbeExprSyntax(&(*pGen),pPiece,p,zCloser);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
		pPiece = &p[1];
	}
	return SXRET_OK;
}
static sxi32 ExprAssembleMatch(ph7_gen_state *pGen,SyToken **ppCur,SyToken *pEnd)
{
	SyToken *pIn = *ppCur;
	sxi32 rc;
	/* Expect 'match' (dispatch in ExprExtractNode guarantees this) */
	if( pIn >= pEnd || (pIn->nType & PH7_TK_KEYWORD) == 0
		|| SX_PTR_TO_INT(pIn->pUserData) != PH7_TKWRD_MATCH ){
		rc = SXERR_SYNTAX;
		goto Synchronize;
	}
	pIn++; /* Jump 'match' */
	/* Optional '(' subject ')' */
	if( pIn < pEnd && (pIn->nType & PH7_TK_LPAREN) ){
		SyToken *pOpen = pIn;
		pIn++;
		/* `match ( $y => { 1 )`: the subject php's parser refuses before a
		 * crossed closer its scanner would */
		rc = PH7_GenProbeBeforeCrossedCloser(&(*pGen),pIn,pEnd,0,0);
		if( rc != SXRET_OK ){
			rc = (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_SYNTAX;
			goto Synchronize;
		}
		PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pIn);
		if( pIn < pEnd ){
			if( pIn == &pOpen[1] ){
				/* `match()`: php's parser names the `)` where the subject belongs
				 * (wanting a closure after a lone attribute group: `match (#[A])`) */
				if( !PH7_GenOperandGroupRefused(pGen,pIn,&rc) ){
					rc = PH7_GenSyntaxError(pGen,pIn,0);
				}
				rc = (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_SYNTAX;
				goto Synchronize;
			}
			pIn++; /* ')' */
			if( pIn >= pEnd || (pIn->nType & PH7_TK_OCB) == 0 ){
				/* Only the arm list may follow the subject: whatever stands there
				 * -- the statement's `;`, an operator, the `)` of an enclosing call,
				 * the end of the file -- is php's parse error, wanting the `{`.
				 * The subject is read first: an error in it is php's answer
				 * (`match ( 1 2 ) $d`). */
				rc = PH7_GenProbeExprSyntax(&(*pGen),&pOpen[1],&pIn[-1],0);
				if( rc != SXRET_OK ){
					rc = (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_SYNTAX;
					goto Synchronize;
				}
				rc = PH7_GenSyntaxError(pGen,pIn < pEnd ? pIn : 0,"\"{\"");
				rc = (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_SYNTAX;
				goto Synchronize;
			}
		}else if( PH7_ExprTokenInStream(pGen,pEnd) && (pEnd->nType & PH7_TK_SEMI) ){
			/* The statement's `;` cuts the subject short (`match ( $y ;`): the
			 * subject's own walk names it, an empty one alone (`match ( ;`) */
			SyToken *pScan;
			sxi32 iInner = 0;
			for( pScan = &pOpen[1] ; pScan < pEnd ; pScan++ ){
				if( pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					iInner++;
				}else if( (pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) && iInner > 0 ){
					iInner--;
				}
			}
			/* (the subject is a group to php: with nothing nested left open the `;`
			 * wants nothing -- once the subject itself read, `match ( $y { };` being
			 * its `{`) */
			if( iInner == 0 ){
				rc = &pOpen[1] == pEnd ? SXRET_OK : PH7_GenProbeExprSyntax(&(*pGen),&pOpen[1],pEnd,0);
				if( rc == SXRET_OK ){
					rc = PH7_GenSyntaxError(pGen,pEnd,0);
				}
			}else{
				rc = ExprUnterminatedList(&(*pGen),pOpen);
			}
			rc = (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_SYNTAX;
			goto Synchronize;
		}
	}
	/* Optional '{' arms '}' */
	if( pIn < pEnd && (pIn->nType & PH7_TK_OCB) ){
		pIn++;
		PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_OCB,PH7_TK_CCB,&pIn);
		if( pIn < pEnd ){
			pIn++; /* '}' */
		}
	}
	rc = SXRET_OK;
Synchronize:
	*ppCur = pIn;
	return rc;
}
/*
 * PHP 8.5 `clone (`: tell the clone() CALL form from the clone OPERATOR applied to a
 * parenthesised operand. php's grammar has both, and its parser resolves the conflict
 * by continuing the parenthesised expression whenever the token after the ')' can
 * dereference it — so `clone ($a)->b()` clones what `b()` returns, `clone ($c)[0]`
 * clones the ELEMENT and `clone ($f)()` clones the call's result, while a plain
 * `clone ($a)` (nothing dereferencing) is the one-argument call, which means the same
 * thing either way. PHL took the call form for every `clone (`, so the receiver was
 * cloned and the member access ran on the ORIGINAL — a silent wrong answer with no
 * diagnostic, out of `clone (new A)->b()`.
 *
 * pClone points at the 'clone' token and pClone[1] at its '('. Returns TRUE when the
 * call-form branch should take the tokens (including the unterminated case, which that
 * branch reports), FALSE to leave them to the precedence-1 operator path.
 */
static int CloneCallFormFollows(SyToken *pClone,SyToken *pEnd)
{
	SyToken *pNext = &pClone[2]; /* first token inside the '(' */
	PH7_DelimitNestedTokens(pNext,pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pNext);
	if( pNext >= pEnd ){
		return TRUE; /* unterminated '(' — the call-form branch raises php's ')' error */
	}
	pNext++; /* step past the matching ')' */
	if( pNext >= pEnd ){
		return TRUE;
	}
	if( pNext->nType & (PH7_TK_OSB /*'['*/|PH7_TK_LPAREN /*'('*/) ){
		return FALSE;
	}
	if( (pNext->nType & PH7_TK_OP) && pNext->pUserData ){
		sxi32 iOp = ((const ph7_expr_op *)pNext->pUserData)->iOp;
		if( iOp == EXPR_OP_ARROW || iOp == EXPR_OP_NULLSAFE_ARROW || iOp == EXPR_OP_DC ){
			return FALSE;
		}
	}
	return TRUE;
}
/*
 * Extract a single expression node from the input.
 * On success store the freshly extractd node in ppNode.
 * When errors,PH7 take care of generating the appropriate error message.
 * An expression node can be a variable [i.e: $var],an operator [i.e: ++]
 * an annonymous function [i.e: function(){ return "Hello"; }, a double/single
 * quoted string, a heredoc/nowdoc,a literal [i.e: PHP_EOL],a namespace path
 * [i.e: namespaces\path\to..],a array/list [i.e: array(4,5,6)] and so on.
 */
/*
 * Where a KEYWORD-headed operand ends: `yield <expr>`, `throw <expr>` and the
 * one-operand language constructs (`print`, `include`, `require`, …) each take
 * the rest of the enclosing group, so PH7_DelimitNestedTokens is the right shape
 * for them — EXCEPT that php's grammar gives them `expr`, and a top-level COMMA
 * is not part of an `expr`. In an ARGUMENT LIST that comma is the separator, so
 * `f(yield 1, 2)` and `f(print "p", 2)` are two arguments in php; here the
 * operand ran straight past it and the leftover `, 2` came back as
 * `syntax error, unexpected token ","` on source php runs. (An ARRAY literal
 * never showed it: its body is re-split on commas before these nodes are ever
 * extracted.) At statement level nothing legitimate follows such an operand with
 * a comma, so stopping is php's answer there too — `yield 1, 2;` and
 * `print "a", "b";` stay the parse error both engines already gave.
 */
/*
 * TRUE for an operator token that cannot START an expression: one that only ever
 * stands between two operands (`*`, `==`, `??`, `?`, `instanceof`, `and`, ...).
 * After a `yield` php reads such a token as ending a BARE yield -- `yield * 2` is
 * `(yield) * 2` -- because no yielded value can begin with it. A sign, `!`, `~`,
 * `@`, `++`/`--`, a cast, `new` and `clone` can begin one, and member access
 * belongs to no operand at all.
 */
static int ExprTokenIsInfixOnly(SyToken *pTok)
{
	const ph7_expr_op *pOp;
	if( (pTok->nType & PH7_TK_OP) == 0 || pTok->pUserData == 0 ){
		return 0;
	}
	pOp = (const ph7_expr_op *)pTok->pUserData;
	switch( pOp->iOp ){
	case EXPR_OP_NEW: case EXPR_OP_CLONE: case EXPR_OP_TYPECAST:
	case EXPR_OP_BITNOT: case EXPR_OP_LOGNOT: case EXPR_OP_ALT:
	case EXPR_OP_INCR: case EXPR_OP_DECR: case EXPR_OP_UMINUS: case EXPR_OP_UPLUS:
	case EXPR_OP_ADD: case EXPR_OP_SUB:
	case EXPR_OP_ARROW: case EXPR_OP_NULLSAFE_ARROW: case EXPR_OP_DC:
	case EXPR_OP_SUBSCRIPT: case EXPR_OP_FUNC_CALL:
		return 0;
	default:
		return 1;
	}
}
/*
 * Whether the `:` at pColon begins a closure's return type: right after the
 * `)` of a `function`/`fn` parameter list or a `use` list (`yield function ()
 * use ($c): int {}`). pFloor bounds the walk back to that list's `(`.
 */
static int ExprColonOpensReturnType(const SyToken *pColon,const SyToken *pFloor)
{
	const SyToken *p = &pColon[-1];
	sxi32 iDepth = 0;
	sxu32 nKw;
	if( pColon <= pFloor || (p->nType & PH7_TK_RPAREN) == 0 ){
		return 0;
	}
	for( ; p >= pFloor ; p-- ){
		if( p->nType & PH7_TK_RPAREN ){
			iDepth++;
		}else if( (p->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
			break;
		}
	}
	if( p <= pFloor ){
		return 0;
	}
	p--;
	if( (p->nType & PH7_TK_AMPER) && p > pFloor ){
		p--;   /* `function &(` */
	}
	if( (p->nType & PH7_TK_KEYWORD) == 0 ){
		return 0;
	}
	nKw = (sxu32)SX_PTR_TO_INT(p->pUserData);
	return nKw == PH7_TKWRD_FUNCTION || nKw == PH7_TKWRD_FN || nKw == PH7_TKWRD_USE;
}
static void ExprDelimitKeywordOperand(SyToken *pIn,SyToken *pEnd,SyToken **ppEnd,int bWordLogicEnds)
{
	SyToken *pCur = pIn;
	sxi32 iNest = 1;
	sxi32 iQuesty = 0;   /* `?`s opened inside the operand and still unclosed */
	for(;;){
		if( pCur >= pEnd ){
			break;
		}
		if( (pCur->nType & PH7_TK_COMMA) && iNest <= 1 ){
			break;
		}
		/* Every construct that shares this delimiter -- `include`/`require` and
		 * their `_once` forms, `print`, `echo`, `throw`, `yield` -- sits BELOW the
		 * ternary in php's precedence table, so a `:` that closes a `?` opened
		 * OUTSIDE the operand ends it: `c ? include $f : null` includes $f and the
		 * `: null` is the ternary's. A `?` opened INSIDE takes its own `:` with it,
		 * which is the other half of the same rule -- `include $f ? "y" : "n"`
		 * includes the whole conditional's answer, and `include $f ?: 1` the elvis
		 * one. Swallowing the `:` regardless left `? <operand>` with no colon, and
		 * every `cond ? require $file : null` bootstrap failed to parse. `??` and
		 * `?->` are their own tokens, so the one-byte test cannot see them, and a
		 * named argument's `:` sits inside parentheses at iNest >= 2. */
		/* `print` and `yield` sit ABOVE the word forms of the logical operators
		 * in php's table (`include`, `require` and `throw` below them), so an
		 * `and`, `or` or `xor` outside any group ends their operand: `$r = yield 7
		 * and false` yields 7, and `print "a" and false` prints "a". */
		if( bWordLogicEnds && iNest <= 1 && iQuesty < 1 && (pCur->nType & PH7_TK_OP)
		 && ( (pCur->sData.nByte == 3 && (SyStrnicmp(pCur->sData.zString,"and",3) == 0
		                               || SyStrnicmp(pCur->sData.zString,"xor",3) == 0))
		   || (pCur->sData.nByte == 2 && SyStrnicmp(pCur->sData.zString,"or",2) == 0) ) ){
			break;
		}
		if( iNest <= 1 && (pCur->nType & PH7_TK_OP)
		 && pCur->sData.nByte == 1 && pCur->sData.zString[0] == '?' ){
			iQuesty++;
		}else if( iNest <= 1 && (pCur->nType & PH7_TK_COLON) && !ExprColonOpensReturnType(pCur,pIn) ){
			if( iQuesty < 1 ){
				break;
			}
			iQuesty--;
		}
		if( pCur->nType & (PH7_TK_LPAREN|PH7_TK_OCB|PH7_TK_OSB) ){
			iNest++;
		}else if( pCur->nType & (PH7_TK_RPAREN|PH7_TK_CCB|PH7_TK_CSB) ){
			iNest--;
			if( iNest <= 0 ){
				break;
			}
		}
		pCur++;
	}
	*ppEnd = pCur;
}
/*
 * php's RESERVED words: each is a token of its own to php's scanner, so outside
 * a name (`Foo::class`, `$o->list()`, `abstract\Name`, a named argument's label)
 * it is never a constant, a function or a class. The kind says what php's
 * grammar does with one at the head of an operand. The lexer's keyword set is
 * not this one -- `int`, `self` and `parent` are keywords there and names to
 * php, `callable` and `readonly` the other way round -- so a word is judged by
 * its TEXT.
 */
static const struct {
	const char *zWord;
	int iKind;
} aReserved[] = {
	{ "abstract", PH7_RSV_STRAY }, { "and", PH7_RSV_STRAY }, { "as", PH7_RSV_STRAY },
	{ "break", PH7_RSV_STRAY }, { "callable", PH7_RSV_STRAY }, { "case", PH7_RSV_STRAY },
	{ "catch", PH7_RSV_STRAY }, { "class", PH7_RSV_STRAY }, { "const", PH7_RSV_STRAY },
	{ "continue", PH7_RSV_STRAY }, { "declare", PH7_RSV_STRAY }, { "default", PH7_RSV_STRAY },
	{ "do", PH7_RSV_STRAY }, { "echo", PH7_RSV_STRAY }, { "else", PH7_RSV_STRAY },
	{ "elseif", PH7_RSV_STRAY }, { "enddeclare", PH7_RSV_STRAY }, { "endfor", PH7_RSV_STRAY },
	{ "endforeach", PH7_RSV_STRAY }, { "endif", PH7_RSV_STRAY }, { "endswitch", PH7_RSV_STRAY },
	{ "endwhile", PH7_RSV_STRAY }, { "extends", PH7_RSV_STRAY }, { "final", PH7_RSV_STRAY },
	{ "finally", PH7_RSV_STRAY }, { "for", PH7_RSV_STRAY }, { "foreach", PH7_RSV_STRAY },
	{ "global", PH7_RSV_STRAY }, { "goto", PH7_RSV_STRAY }, { "if", PH7_RSV_STRAY },
	{ "implements", PH7_RSV_STRAY }, { "instanceof", PH7_RSV_STRAY }, { "insteadof", PH7_RSV_STRAY },
	{ "interface", PH7_RSV_STRAY }, { "namespace", PH7_RSV_STRAY }, { "or", PH7_RSV_STRAY },
	{ "private", PH7_RSV_STRAY }, { "protected", PH7_RSV_STRAY }, { "public", PH7_RSV_STRAY },
	{ "return", PH7_RSV_STRAY }, { "switch", PH7_RSV_STRAY }, { "trait", PH7_RSV_STRAY },
	{ "try", PH7_RSV_STRAY }, { "unset", PH7_RSV_STRAY }, { "use", PH7_RSV_STRAY },
	{ "var", PH7_RSV_STRAY }, { "while", PH7_RSV_STRAY }, { "xor", PH7_RSV_STRAY },
	{ "__halt_compiler", PH7_RSV_STRAY },
	{ "array", PH7_RSV_PAREN }, { "empty", PH7_RSV_PAREN }, { "eval", PH7_RSV_PAREN },
	{ "isset", PH7_RSV_PAREN }, { "list", PH7_RSV_PAREN }, { "match", PH7_RSV_PAREN },
	{ "readonly", PH7_RSV_PAREN },
	{ "fn", PH7_RSV_FUNC }, { "function", PH7_RSV_FUNC },
	{ "new", PH7_RSV_NEW },
	{ "clone", PH7_RSV_PREFIX }, { "include", PH7_RSV_PREFIX }, { "include_once", PH7_RSV_PREFIX },
	{ "print", PH7_RSV_PREFIX }, { "require", PH7_RSV_PREFIX }, { "require_once", PH7_RSV_PREFIX },
	{ "throw", PH7_RSV_PREFIX },
	{ "static", PH7_RSV_STATIC },
	{ "exit", PH7_RSV_OPERAND }, { "die", PH7_RSV_OPERAND }, { "yield", PH7_RSV_OPERAND },
	{ "__line__", PH7_RSV_MAGIC }, { "__file__", PH7_RSV_MAGIC }, { "__dir__", PH7_RSV_MAGIC },
	{ "__function__", PH7_RSV_MAGIC }, { "__class__", PH7_RSV_MAGIC }, { "__method__", PH7_RSV_MAGIC },
	{ "__namespace__", PH7_RSV_MAGIC }, { "__trait__", PH7_RSV_MAGIC }, { "__property__", PH7_RSV_MAGIC },
};
PH7_PRIVATE int PH7_ReservedWordKind(const SyToken *pTok)
{
	sxu32 n;
	if( (pTok->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) == 0 || (pTok->nType & PH7_TK_MEMBER_NAME) ){
		return PH7_RSV_NONE;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(aReserved) ; ++n ){
		if( SyStrlen(aReserved[n].zWord) == pTok->sData.nByte
		 && SyStrnicmp(aReserved[n].zWord,pTok->sData.zString,pTok->sData.nByte) == 0 ){
			return aReserved[n].iKind;
		}
	}
	return PH7_RSV_NONE;
}
/*
 * Whether pTok, right after a by-reference `&` (an array entry's, a foreach
 * value's), opens no php `variable`: a number, an operator other than `new`, a
 * cast, a reserved word that names nothing (`function`, `match`, `clone`,
 * `isset`...). php's parser names it bare. A name, `$`, a group, a literal
 * array or string, `static`, a magic constant and `namespace\A` all open one,
 * and what follows them is their own paths' to judge. pEnd bounds the look at
 * the token after `namespace`.
 */
PH7_PRIVATE int PH7_ExprByRefOperandRefused(const SyToken *pTok,const SyToken *pEnd)
{
	if( pTok->nType & (PH7_TK_DOLLAR|PH7_TK_NSSEP|PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_FQNAME
	                   |PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_HEREDOC|PH7_TK_NOWDOC) ){
		return (pTok->nType & PH7_TK_OP) && pTok->pUserData
			&& ((const ph7_expr_op *)pTok->pUserData)->iOp == EXPR_OP_TYPECAST;   /* `(int)` */
	}
	if( pTok->nType & (PH7_TK_NUM|PH7_TK_AMPER|PH7_TK_BSTR) ){
		return 1;
	}
	if( pTok->nType & PH7_TK_OP ){
		return !(pTok->pUserData && ((const ph7_expr_op *)pTok->pUserData)->iOp == EXPR_OP_NEW);
	}
	switch( PH7_ReservedWordKind(pTok) ){
	case PH7_RSV_NONE: case PH7_RSV_NEW: case PH7_RSV_STATIC: case PH7_RSV_MAGIC:
		return 0;
	case PH7_RSV_PAREN:
		/* `array(...)` is a literal, `readonly` a function's name */
		return !( (pTok->sData.nByte == sizeof("array")-1
		           && SyStrnicmp(pTok->sData.zString,"array",sizeof("array")-1) == 0)
		       || (pTok->sData.nByte == sizeof("readonly")-1
		           && SyStrnicmp(pTok->sData.zString,"readonly",sizeof("readonly")-1) == 0) );
	case PH7_RSV_STRAY:
		return !( pTok->sData.nByte == sizeof("namespace")-1
		       && SyStrnicmp(pTok->sData.zString,"namespace",sizeof("namespace")-1) == 0
		       && &pTok[1] < pEnd && (pTok[1].nType & PH7_TK_NSSEP) );
	default:
		return 1;
	}
}
/* Whether pTok can open an operand: what a prefix construct needs on its right. */
PH7_PRIVATE int PH7_ExprTokenOpensOperand(const SyToken *pTok)
{
	if( pTok->nType & (PH7_TK_OSB|PH7_TK_LPAREN) ){
		return 1;   /* also lexed as the subscript / call operator */
	}
	if( pTok->nType & (PH7_TK_SEMI|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_COMMA
	                   |PH7_TK_COLON|PH7_TK_ARRAY_OP|PH7_TK_EQUAL) ){
		return 0;
	}
	if( (pTok->nType & PH7_TK_OP) && pTok->pUserData ){
		switch( ((const ph7_expr_op *)pTok->pUserData)->iOp ){
		case EXPR_OP_NEW: case EXPR_OP_CLONE: case EXPR_OP_INCR: case EXPR_OP_DECR:
		case EXPR_OP_BITNOT: case EXPR_OP_UMINUS: case EXPR_OP_UPLUS: case EXPR_OP_TYPECAST:
		case EXPR_OP_ALT: case EXPR_OP_LOGNOT: case EXPR_OP_ADD: case EXPR_OP_SUB:
			return 1;
		default:
			return 0;
		}
	}
	return 1;
}
/*
 * Is pWord -- `array`, `isset`, `match`, `readonly`... with no `(` after it --
 * something other than a construct's name, inside the bracket pLevel opened?
 * A member's name or a namespaced one, `new readonly class`, a named
 * argument's label (`f( isset:`, the label's own rule), and a type: in a
 * closure's parameter list or `use`, or `array` after a return type's `:`.
 */
static int ExprWordParenIsTypeAt(ph7_gen_state *pGen,const SyToken *pLevel,const SyToken *pWord)
{
	const SyToken *pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pWord <= pBase || GenStateTokIsArrowOrDc(&pWord[-1]) || (pWord[-1].nType & PH7_TK_NSSEP) ){
		return 1;
	}
	if( ExprFollowsNew(pGen,pWord) ){
		return 1;
	}
	if( (pWord[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) && ExprInCallArguments(pGen,pWord) ){
		return 1;
	}
	if( (pLevel->nType & PH7_TK_LPAREN) && pLevel > pBase
	 && ( PH7_ReservedWordKind(&pLevel[-1]) == PH7_RSV_FUNC
	   || ( (pLevel[-1].nType & PH7_TK_AMPER) && &pLevel[-1] > pBase && PH7_ReservedWordKind(&pLevel[-2]) == PH7_RSV_FUNC )
	   || ( (pLevel[-1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_USE ) ) ){
		return 1;
	}
	if( pWord->sData.nByte == sizeof("array")-1 && SyStrnicmp(pWord->sData.zString,"array",sizeof("array")-1) == 0
	 && ( (pWord[-1].nType & PH7_TK_COLON)
	   || ( pWord[-1].sData.nByte == 1 && (pWord[-1].sData.zString[0] == '|'
	     || (pWord[-1].sData.zString[0] == '?' && &pWord[-1] > pBase && (pWord[-2].nType & PH7_TK_COLON))) ) ) ){
		return 1;
	}
	return 0;
}
/*
 * Is the assignment operator at pOp written right after a by-reference source,
 * the variable after `=&` (`$s = & $o -> p = 1`)? php's `variable = & variable`
 * is an expression no operator writes to, so its parser names pOp.
 */
static int ExprAssignAfterByRefSource(ph7_gen_state *pGen,const SyToken *pOp)
{
	const SyToken *pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	const SyToken *q = &pOp[-1];
	if( PH7_ExprTokenInStream(pGen,(SyToken *)pOp) != pOp ){
		return 0;   /* (a synthesized slice: a promoted parameter's assignment) */
	}
	for(;;){
		if( q <= pBase ){
			return 0;
		}
		if( q->nType & (PH7_TK_CSB|PH7_TK_RPAREN|PH7_TK_CCB) ){
			sxi32 iDepth = 0;
			for( ; q > pBase ; q-- ){
				if( q->nType & (PH7_TK_CSB|PH7_TK_RPAREN|PH7_TK_CCB) ){
					iDepth++;
				}else if( (q->nType & (PH7_TK_OSB|PH7_TK_LPAREN|PH7_TK_OCB)) && --iDepth == 0 ){
					break;
				}
			}
			if( q <= pBase ){
				return 0;
			}
			q--;   /* (what the subscript, the call or the braced name hangs off) */
			if( q->nType & PH7_TK_DOLLAR ){
				break;   /* `${...}` */
			}
			if( GenStateTokIsArrowOrDc(q) ){
				q--;
			}
			continue;
		}
		if( (q->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && GenStateTokIsArrowOrDc(&q[-1]) ){
			q -= 2;
			continue;
		}
		if( (q->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && (q[-1].nType & PH7_TK_DOLLAR) ){
			q--;
			while( q > pBase && (q[-1].nType & PH7_TK_DOLLAR) ){
				q--;
			}
			if( q > &pBase[1] && GenStateTokIsArrowOrDc(&q[-1]) && (q[-1].sData.zString[0] == ':') ){
				q -= 2;   /* `A::$p`, `\N\A::$p`, `$o::$p` */
				if( q->nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
					while( q > &pBase[1] && (q[-1].nType & PH7_TK_NSSEP) ){
						q--;
						if( q[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
							q--;
						}
					}
					if( q > pBase && (q[-1].nType & PH7_TK_DOLLAR) ){
						continue;   /* (`$o::$p`: the object's own name) */
					}
					break;
				}
				continue;
			}
			break;
		}
		if( q->nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
			/* a function's or a class's name heads the chain (`f() -> p`, `A::f()`) */
			while( q > &pBase[1] && (q[-1].nType & PH7_TK_NSSEP) ){
				q--;
				if( q[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
					q--;
				}
			}
			break;
		}
		return 0;
	}
	if( q <= &pBase[1] ){
		return 0;
	}
	return ( (q[-1].nType & PH7_TK_OP) && q[-1].pUserData
	      && ((const ph7_expr_op *)q[-1].pUserData)->iOp == EXPR_OP_REF )
	    || ( (q[-1].nType & PH7_TK_AMPER) && (q[-2].nType & PH7_TK_EQUAL) );
}
/*
 * Whether pTok sits inside a call's argument list: the innermost bracket still
 * open before it is a call's `(`. The token before that `(` says whether it
 * is a call's: a name, a `)`/`]`/`}` result, or `static`/`self`/`parent`; a
 * construct's own `(` (`if (`, `array(`, `isset(`) is not.
 */
static int ExprInCallArguments(ph7_gen_state *pGen,const SyToken *pTok)
{
	const SyToken *pBase,*pCur,*pPrev;
	sxi32 iDepth = 0;
	if( pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pTok <= pBase || pTok > &pBase[SySetUsed(pGen->pTokenSet)] ){
		return 0;
	}
	for( pCur = &pTok[-1] ; pCur >= pBase ; pCur-- ){
		if( pCur->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( pCur->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth > 0 ){
				iDepth--;
				continue;
			}
			if( (pCur->nType & PH7_TK_LPAREN) == 0 || pCur == pBase ){
				return 0;
			}
			pPrev = &pCur[-1];
			if( pPrev->nType & PH7_TK_RPAREN ){
				/* ...unless that `)` closes a control structure's header (`if (1) (`):
				 * the `(` then opens a statement of its own */
				const SyToken *pOpen;
				sxi32 iBack = 0;
				for( pOpen = &pPrev[-1] ; pOpen >= pBase ; pOpen-- ){
					if( pOpen->nType & PH7_TK_RPAREN ){
						iBack++;
					}else if( (pOpen->nType & PH7_TK_LPAREN) && iBack-- == 0 ){
						break;
					}
				}
				if( pOpen > pBase && (pOpen[-1].nType & PH7_TK_KEYWORD) ){
					sxu32 nHead = (sxu32)SX_PTR_TO_INT(pOpen[-1].pUserData);
					if( nHead == PH7_TKWRD_IF || nHead == PH7_TKWRD_ELIF || nHead == PH7_TKWRD_WHILE
					 || nHead == PH7_TKWRD_FOR || nHead == PH7_TKWRD_FOREACH || nHead == PH7_TKWRD_SWITCH
					 || nHead == PH7_TKWRD_DECLARE ){
						return 0;
					}
				}
				return 1;
			}
			if( pPrev->nType & PH7_TK_CSB ){
				return 1;
			}
			if( pPrev->nType & PH7_TK_CCB ){
				/* a `}` is a callee only closing a braced name (`$o->{$m}(`, `${$f}(`):
				 * after a block, a closure's or a match's body the `(` opens a group */
				const SyToken *pOpen;
				sxi32 iBack = 0;
				for( pOpen = &pPrev[-1] ; pOpen >= pBase ; pOpen-- ){
					if( pOpen->nType & PH7_TK_CCB ){
						iBack++;
					}else if( (pOpen->nType & PH7_TK_OCB) && iBack-- == 0 ){
						break;
					}
				}
				return pOpen > pBase && ( (pOpen[-1].nType & PH7_TK_DOLLAR)
					|| ((pOpen[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pOpen[-1])) );
			}
			if( pPrev > pBase && (pPrev[-1].nType & PH7_TK_DOLLAR) ){
				return 1;   /* `$fn(`, `$list(`: a variable's name, whatever its word */
			}
			if( pPrev->nType & (PH7_TK_SSTR|PH7_TK_DSTR) ){
				return 1;   /* `"strlen"(`: a string names the callable */
			}
			if( pPrev > pBase && (pPrev->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
			 && (pPrev[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pPrev[-1]) ){
				return 1;   /* `A::and(`, `$o->list(`: a member's name, whatever its word */
			}
			if( pPrev->nType & PH7_TK_KEYWORD ){
				sxu32 nKw = (sxu32)SX_PTR_TO_INT(pPrev->pUserData);
				if( nKw == PH7_TKWRD_CLASS ){
					/* `new class (1, 2)`, `new readonly class (`: the anonymous
					 * class's constructor arguments */
					return ExprFollowsNew(pGen,pPrev)
						|| ( pPrev > pBase && pPrev[-1].sData.nByte == sizeof("readonly")-1
						  && SyStrnicmp(pPrev[-1].sData.zString,"readonly",sizeof("readonly")-1) == 0
						  && ExprFollowsNew(pGen,&pPrev[-1]) );
				}
				return nKw == PH7_TKWRD_STATIC || nKw == PH7_TKWRD_SELF || nKw == PH7_TKWRD_PARENT
					|| nKw == PH7_TKWRD_EXIT || nKw == PH7_TKWRD_DIE   /* (`exit(` is a call to php 8.4+) */
					|| (pPrev->nType & PH7_TK_MEMBER_NAME) != 0
					|| PH7_ReservedWordKind(pPrev) == PH7_RSV_NONE;   /* (a word php reads as a name: `int (`) */
			}
			if( ExprYieldFromAt(pGen,pPrev) ){
				return 0;   /* `yield from (`: the operand's group, no call */
			}
			return (pPrev->nType & PH7_TK_ID) && (pPrev->nType & PH7_TK_OP) == 0
				&& ( PH7_ReservedWordKind(pPrev) == PH7_RSV_NONE
				  /* `readonly(...)` is a function call to php's parser (8.2+) */
				  || ( pPrev->sData.nByte == sizeof("readonly")-1
				    && SyStrnicmp(pPrev->sData.zString,"readonly",sizeof("readonly")-1) == 0 ) );
		}else if( iDepth == 0 && (pCur->nType & PH7_TK_SEMI) ){
			return 0;
		}
	}
	return 0;
}
/*
 * Whether the innermost bracket still open before pTok is the `(` of the
 * construct keyword nKw (isset, unset).
 */
static int ExprInKeywordArguments(ph7_gen_state *pGen,const SyToken *pTok,sxu32 nKw)
{
	const SyToken *pBase,*pCur;
	sxi32 iDepth = 0;
	if( pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pTok <= pBase || pTok > &pBase[SySetUsed(pGen->pTokenSet)] ){
		return 0;
	}
	for( pCur = &pTok[-1] ; pCur > pBase ; pCur-- ){
		if( pCur->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( pCur->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth > 0 ){
				iDepth--;
				continue;
			}
			return (pCur->nType & PH7_TK_LPAREN) && (pCur[-1].nType & PH7_TK_KEYWORD)
				&& (pCur[-1].nType & PH7_TK_MEMBER_NAME) == 0
				&& (sxu32)SX_PTR_TO_INT(pCur[-1].pUserData) == nKw;
		}else if( iDepth == 0 && (pCur->nType & PH7_TK_SEMI) ){
			return 0;
		}
	}
	return 0;
}
static int ExprInIssetArguments(ph7_gen_state *pGen,const SyToken *pTok)
{
	return ExprInKeywordArguments(pGen,pTok,PH7_TKWRD_ISSET);
}
/*
 * Whether pTok opens a call's ARGUMENT -- it follows the call's `(` or one of
 * its commas -- where php reads any reserved word as a possible named-argument
 * label.
 */
static int ExprAtArgumentStart(ph7_gen_state *pGen,const SyToken *pTok)
{
	if( pGen->pTokenSet == 0 || pTok <= (const SyToken *)SySetBasePtr(pGen->pTokenSet)
	 || (pTok[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) == 0 ){
		return 0;
	}
	return ExprInCallArguments(pGen,pTok);
}
/*
 * The ", expecting" tail for a stray token pTok inside a call's argument list
 * once an argument has been read (`f(1 => 2)`, `f(1, ;`): php has reduced the
 * argument and wants the list's `)`. Right after the `(`, a `:` label or an
 * operator it still wants an argument, and names no tail.
 */
/* Does pTok END an operand: a name or variable, a literal, a closing bracket? */
/* Whether pTok is the `from` of a `yield from`, one token to php's scanner. */
static int ExprYieldFromAt(ph7_gen_state *pGen,const SyToken *pTok)
{
	return pTok->sData.nByte == sizeof("from")-1 && SyStrnicmp(pTok->sData.zString,"from",sizeof("from")-1) == 0
		&& pGen->pTokenSet && pTok > (const SyToken *)SySetBasePtr(pGen->pTokenSet)
		&& (pTok[-1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_YIELD;
}
static int ExprTokenEndsOperand(const SyToken *pTok)
{
	if( (pTok->nType & (PH7_TK_KEYWORD|PH7_TK_ID|PH7_TK_OP)) == PH7_TK_KEYWORD
	 && PH7_ReservedWordKind(pTok) == PH7_RSV_NONE ){
		return 1;   /* a word this lexer keys that php reserves not (`int`, `string`): a name */
	}
	return (pTok->nType & (PH7_TK_ID|PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB))
		&& ((pTok->nType & PH7_TK_OP) == 0 || (pTok->nType & PH7_TK_RPAREN));
}
/* Is pTok a postfix `++`/`--` (`$i++`): one right after an operand, so it ends
 * that operand too? */
static int ExprTokenIsPostfixStep(ph7_gen_state *pGen,const SyToken *pTok)
{
	return (pTok->nType & PH7_TK_OP) && pTok->pUserData
		&& ( ((const ph7_expr_op *)pTok->pUserData)->iOp == EXPR_OP_INCR
		  || ((const ph7_expr_op *)pTok->pUserData)->iOp == EXPR_OP_DECR )
		&& pTok > (const SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprTokenEndsOperand(&pTok[-1]);
}
/*
 * Does the `{` at pBrace open a BODY inside an expression -- a closure's
 * (`function () {`, `fn` never has one, `use ($a) {`, `): int {`), a `match`'s
 * arm list or an anonymous class's (`class {`, `class (1) {`) -- rather than
 * stand where php's parser would refuse it? pFloor bounds the look back.
 */
/*
 * Do the tokens back from pPrev (to pFloor) make an anonymous class's header
 * so far -- `class`, its constructor arguments, `extends`/`implements` and the
 * names and commas after them (`class (1) extends P implements Q, R`)?
 */
static int ExprAnonClassHeaderBefore(const SyToken *pPrev,const SyToken *pFloor)
{
	const SyToken *p = pPrev;
	while( p > pFloor && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP|PH7_TK_COMMA)) ){
		if( (p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_CLASS ){
			return 1;
		}
		if( (p->nType & PH7_TK_ID) && p > pFloor && (p[-1].nType & PH7_TK_DOLLAR) ){
			return 0;   /* a variable */
		}
		p--;
	}
	if( p > pFloor && (p->nType & PH7_TK_RPAREN) ){
		sxi32 iDepth = 0;
		for( ; p > pFloor ; p-- ){
			if( p->nType & PH7_TK_RPAREN ){
				iDepth++;
			}else if( (p->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
				break;
			}
		}
		return p > pFloor && (p[-1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p[-1].pUserData) == PH7_TKWRD_CLASS;
	}
	return (p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_CLASS;
}
static int ExprBraceOpensBody(const SyToken *pBrace,const SyToken *pFloor)
{
	const SyToken *pPrev = &pBrace[-1];
	if( pPrev < pFloor ){
		return 0;
	}
	if( pPrev->nType & PH7_TK_RPAREN ){
		return 1;
	}
	if( (pPrev->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPrev->pUserData) == PH7_TKWRD_CLASS ){
		return 1;
	}
	if( ExprAnonClassHeaderBefore(pPrev,pFloor) ){
		return 1;   /* `class (1) extends P implements Q, R {` */
	}
	/* A return type: walk back over its names and `?`/`|`/`&` to the `:` after `)`. */
	while( pPrev > pFloor && ( (pPrev->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP))
	 || ((pPrev->nType & PH7_TK_OP) && pPrev->sData.nByte == 1
	     && (pPrev->sData.zString[0] == '?' || pPrev->sData.zString[0] == '|' || pPrev->sData.zString[0] == '&')) ) ){
		if( (pPrev->nType & PH7_TK_ID) && (pPrev[-1].nType & PH7_TK_DOLLAR) ){
			return 0;   /* a variable, `[$a {` */
		}
		pPrev--;
	}
	return pPrev > pFloor && (pPrev->nType & PH7_TK_COLON) && (pPrev[-1].nType & PH7_TK_RPAREN);
}
static const char * ExprArgumentTail(ph7_gen_state *pGen,const SyToken *pTok)
{
	const SyToken *pPrev;
	if( pGen->pTokenSet == 0 || pTok <= (const SyToken *)SySetBasePtr(pGen->pTokenSet) ){
		return 0;
	}
	pPrev = &pTok[-1];
	if( (pPrev->nType & PH7_TK_COMMA) == 0 && (!ExprTokenEndsOperand(pPrev) || ExprYieldFromAt(pGen,pPrev))
	 && PH7_ReservedWordKind(pPrev) != PH7_RSV_OPERAND ){   /* a bare `yield`, `exit` is one */
		return 0;
	}
	/* isset()'s list is not a call's, but php's parser wants its `)` the same way;
	 * unset()'s after a comma (after a variable it wants the variable to go on) */
	return ( ExprInCallArguments(pGen,pTok) || ExprInIssetArguments(pGen,pTok)
	      || ( (pPrev->nType & PH7_TK_COMMA) && ExprInKeywordArguments(pGen,pTok,PH7_TKWRD_UNSET) ) )
		? "\")\"" : 0;
}
/*
 * An array literal -- `[` or `array(`/`list(`, opened at pOpen -- whose closer
 * was not found inside the slice. php's scanner meets a closer that is not
 * this one first (`[1)` is "Unclosed '[' does not match ')'"), so look past
 * the slice -- a statement head hands over only what its own `)` encloses --
 * but not past a `;` or a brace, where its parser would have spoken. A
 * closure's, match's or anonymous class's body inside the literal nests.
 */
/* Is pTok the `->`, `?->` or `::` operator? */
static int GenStateTokIsArrowOrDc(const SyToken *pTok)
{
	return (pTok->sData.nByte == 2 && (SyMemcmp(pTok->sData.zString,"->",2) == 0 || SyMemcmp(pTok->sData.zString,"::",2) == 0))
		|| (pTok->sData.nByte == 3 && SyMemcmp(pTok->sData.zString,"?->",3) == 0);
}
/*
 * Whether the assignment operator at pOp has a literal, a constant or a
 * parenthesised group right before it -- no variable php's grammar writes to
 * (`3 =`, `FOO =`, `A::K =`, `( $d ) =`), read off the tokens.
 */
static int ExprTokenWritesNoVariable(ph7_gen_state *pGen,const SyToken *pOp)
{
	const SyToken *pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	const SyToken *pPrev;
	if( pOp <= pBase ){
		return 0;
	}
	pPrev = &pOp[-1];
	if( pPrev->nType & (PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR) ){
		return 1;
	}
	if( (pPrev->nType & PH7_TK_ID) && (pPrev->nType & (PH7_TK_KEYWORD|PH7_TK_OP)) == 0 ){
		/* a name: a constant, unless it is a variable's or a property's */
		return !( pPrev > pBase && ( (pPrev[-1].nType & PH7_TK_DOLLAR)
		       || ( (pPrev[-1].nType & PH7_TK_OP) && pPrev[-1].sData.nByte >= 2
		         && pPrev[-1].sData.zString[pPrev[-1].sData.nByte-1] == '>' ) ) );
	}
	if( pPrev->nType & PH7_TK_RPAREN ){
		/* a group: no callee before its `(` */
		const SyToken *p;
		sxi32 iDepth = 0;
		for( p = &pPrev[-1] ; p >= pBase ; p-- ){
			if( p->nType & PH7_TK_RPAREN ){
				iDepth++;
			}else if( p->nType & PH7_TK_LPAREN ){
				if( iDepth-- == 0 ){
					break;
				}
			}
		}
		return p > pBase && !ExprTokenEndsOperand(&p[-1]) && (p[-1].nType & (PH7_TK_KEYWORD|PH7_TK_DOLLAR)) == 0;
	}
	return 0;
}
/* Whether the bracket pOpen opens an array literal: a `[` no operand comes
 * right before (a subscript's has one), or the `(` of `array(`. */
static int ExprLevelIsLiteral(ph7_gen_state *pGen,const SyToken *pOpen)
{
	if( pOpen <= (const SyToken *)SySetBasePtr(pGen->pTokenSet) ){
		return (pOpen->nType & PH7_TK_OSB) != 0;
	}
	if( pOpen->nType & PH7_TK_OSB ){
		return !ExprTokenEndsOperand(&pOpen[-1]);
	}
	return (pOpen->nType & PH7_TK_LPAREN) && (pOpen[-1].nType & PH7_TK_KEYWORD)
		&& SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_ARRAY;
}
/*
 * Is pTok the `enum` php's scanner makes the declaration's keyword -- `enum`
 * apart from a name after it, not `extends`/`implements` -- where an operand
 * belongs? No expression takes it (`$x = enum E;`); a qualified `\enum`, a
 * member's name, `new enum` and a named argument's label are others' to judge.
 */
static int ExprTokenIsEnumKeyword(ph7_gen_state *pGen,SyToken *pTok,SyToken *pEnd)
{
	SyToken *pNext = &pTok[1];
	if( (pTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 || pTok->sData.nByte != sizeof("enum")-1
	 || SyStrnicmp(pTok->sData.zString,"enum",sizeof("enum")-1) != 0
	 || pNext >= pEnd || (pNext->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
	 || pNext->sData.zString <= &pTok->sData.zString[pTok->sData.nByte]   /* (apart: `enum E`) */
	 || pTok <= (SyToken *)SySetBasePtr(pGen->pTokenSet) ){
		return 0;
	}
	if( (pNext->sData.nByte == sizeof("extends")-1 && SyStrnicmp(pNext->sData.zString,"extends",sizeof("extends")-1) == 0)
	 || (pNext->sData.nByte == sizeof("implements")-1 && SyStrnicmp(pNext->sData.zString,"implements",sizeof("implements")-1) == 0) ){
		return 0;
	}
	if( (pTok[-1].nType & PH7_TK_NSSEP) || GenStateTokIsArrowOrDc(&pTok[-1]) || ExprFollowsNew(pGen,pTok) ){
		return 0;
	}
	return !( (pTok[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) && ExprInCallArguments(pGen,pTok) );
}
/*
 * Is the `:` at pColon a closure's or an arrow function's return-type colon --
 * right after the `)` of its parameter list or of its `use` list?
 */
static int ExprColonOpensReturnTypeAt(ph7_gen_state *pGen,const SyToken *pColon)
{
	const SyToken *pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	const SyToken *p = &pColon[-1];
	sxi32 iDepth = 0;
	if( p <= pBase || (p->nType & PH7_TK_RPAREN) == 0 ){
		return 0;
	}
	for( ; p > pBase ; p-- ){
		if( p->nType & PH7_TK_RPAREN ){
			iDepth++;
		}else if( (p->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
			break;
		}
	}
	if( p <= pBase ){
		return 0;
	}
	p--;
	if( (p->nType & PH7_TK_AMPER) && p > pBase ){
		p--;   /* `function &(` */
	}
	return PH7_ReservedWordKind(p) == PH7_RSV_FUNC
		|| ((p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_USE);
}
/*
 * An `=>` with no key before pOpen in the `list(`/`array(` literal around it
 * (`list ( , => [ )`, `list ( => $x , [ $y $z`): php's parser reads the
 * elements before the bracket first, and names that `=>` wanting the `)`.
 * Answers 1, with *pRc, when it refused.
 */
static int ExprKeylessArrowBefore(ph7_gen_state *pGen,SyToken *pOpen,sxi32 *pRc)
{
	SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	SyToken *pEnc = 0,*pScan,*pKeyless = 0;
	sxi32 iDepth = 0;
	for( pScan = &pOpen[-1] ; pScan > pBase ; pScan-- ){
		if( pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( (pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) && iDepth-- == 0 ){
			pEnc = pScan;
			break;
		}
	}
	if( pEnc == 0 || (pEnc->nType & PH7_TK_LPAREN) == 0 || pEnc <= pBase || (pEnc[-1].nType & PH7_TK_KEYWORD) == 0
	 || ( SX_PTR_TO_INT(pEnc[-1].pUserData) != PH7_TKWRD_LIST && SX_PTR_TO_INT(pEnc[-1].pUserData) != PH7_TKWRD_ARRAY ) ){
		return 0;
	}
	iDepth = 0;
	for( pScan = &pEnc[1] ; pScan < pOpen ; pScan++ ){
		if( pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iDepth++;
		}else if( pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth--;
		}else if( iDepth == 0 && (pScan->nType & PH7_TK_ARRAY_OP)
		       && (pScan[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) ){
			pKeyless = pScan;
			break;
		}
	}
	if( pKeyless == 0 ){
		return 0;
	}
	*pRc = &pEnc[1] < pKeyless ? PH7_GenProbeListElements(pGen,&pEnc[1],pKeyless,
		PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW,"\")\"") : SXRET_OK;
	if( *pRc == SXRET_OK ){
		*pRc = PH7_GenSyntaxError(pGen,pKeyless,"\")\"");
	}
	return 1;
}
/*
 * Does the `]` at pClose end an ARRAY LITERAL (`[3, 4]`), not a subscript (`$a[0]`)?
 * Its `[` opens a literal when what stands before it ends no operand.
 */
static int ExprClosedLiteralBefore(ph7_gen_state *pGen,SyToken *pClose)
{
	SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	SyToken *p = pClose;
	sxi32 iDepth = 0;
	for( ; p >= pBase ; p-- ){
		if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( (p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) && --iDepth == 0 ){
			break;
		}
	}
	if( p < pBase || (p->nType & PH7_TK_OSB) == 0 ){
		return 0;
	}
	return p == pBase || ( !ExprTokenEndsOperand(&p[-1])
		&& (p[-1].nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0 );
}
static sxi32 ExprUnterminatedList(ph7_gen_state *pGen,SyToken *pOpen)
{
	SyToken *pCur;
	sxi32 rc;
	SyToken *pStreamEnd = pGen->pEnd;
	SyToken *pBad = 0;
	SyToken *pEmpty = 0;   /* the `)` of an empty grouping paren met on the way */
	SyToken *pMember = 0;  /* a member operator with no object met on the way */
	SyToken *pArrow = 0;   /* an `=>` in a group or a call nested in the literal */
	const char *zArrowTail = 0;
	char aNest[32];
	sxu32 aNestLine[32];
	SyToken *apNestOpen[32];
	unsigned char aPair[32];   /* per level: 1 = the element's `=>` read, 2 = a fn/yield owns the next */
	unsigned char aQuest[32];  /* per level: the `?` still waiting for their `:` */
	sxi32 nNest = 1;
	if( pGen->pTokenSet && pOpen > (SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprKeylessArrowBefore(pGen,pOpen,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pGen->pTokenSet ){
		SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
		if( pGen->pEnd >= pBase && pGen->pEnd <= &pBase[SySetUsed(pGen->pTokenSet)] ){
			pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
		}
	}
	if( pGen->pTokenSet && pOpen > (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && (pOpen[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pOpen[-1]) ){
		/* `$a?->[ 1 ;`: a member operator wants a name, and php names the bracket
		 * standing in its place before it reads any further */
		rc = PH7_GenSyntaxError(pGen,pOpen,(pOpen[-1].sData.nByte == 2 && pOpen[-1].sData.zString[0] == ':')
			? 0 : "identifier or variable or \"{\" or \"$\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pGen->pTokenSet && pOpen > (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && (pOpen->nType & PH7_TK_LPAREN) && (pOpen[-1].nType & PH7_TK_KEYWORD)
	 && SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_LIST ){
		/* `list ( $a , list ;`: a nested `list` with no `(` after it wants one,
		 * named before the end the statement's `;` cut the list short at */
		SyToken *pTo;
		for( pTo = &pOpen[1] ; pTo < pStreamEnd && (pTo->nType & PH7_TK_SEMI) == 0 ; pTo++ ){}
		rc = ExprBareNestedList(&(*pGen),&pOpen[1],pTo < pStreamEnd ? &pTo[1] : pTo);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	aNest[0] = (pOpen->nType & PH7_TK_LPAREN) ? '(' : '[';
	aNestLine[0] = pOpen->nLine;
	apNestOpen[0] = pOpen;
	aPair[0] = 0;
	aQuest[0] = 0;
	for( pCur = &pOpen[1] ; pCur < pStreamEnd && nNest > 0 && nNest < (sxi32)sizeof(aNest) ; pCur++ ){
		if( aNest[nNest-1] != '{' && ExprLevelIsLiteral(pGen,apNestOpen[nNest-1])
		 && pCur->sData.nByte == 2 && (pCur->sData.zString[0] == '+' || pCur->sData.zString[0] == '-')
		 && pCur->sData.zString[1] == pCur->sData.zString[0]
		 && ( (pCur[-1].nType & (PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR))
		   || ( (pCur[-1].nType & PH7_TK_CSB) && nNest < (sxi32)sizeof(aNest) - 1
		     && pCur[-1].pUserData == 0 && ExprClosedLiteralBefore(pGen,&pCur[-1]) ) ) ){
			/* `[ 1 , 2 ++ ;`: an increment of a value no variable holds is php's
			 * error at the `++`, met before the cut, wanting the literal's closer */
			rc = PH7_GenSyntaxError(pGen,pCur,aNest[nNest-1] == '[' ? "\"]\"" : "\")\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && &pCur[-1] > pOpen
		 && ExprTokenEndsOperand(&pCur[-1]) && (pCur[-1].nType & PH7_TK_CCB) == 0
		 && ( ExprLevelIsLiteral(pGen,apNestOpen[nNest-1])
		   || ( (apNestOpen[nNest-1]->nType & PH7_TK_LPAREN) && apNestOpen[nNest-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		     && (apNestOpen[nNest-1][-1].nType & PH7_TK_KEYWORD)
		     && ( SX_PTR_TO_INT(apNestOpen[nNest-1][-1].pUserData) == PH7_TKWRD_LIST
		       || SX_PTR_TO_INT(apNestOpen[nNest-1][-1].pUserData) == PH7_TKWRD_ARRAY ) ) )
		 && ( ( (pCur->nType & PH7_TK_OP) && pCur->pUserData
		     && ( ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_NEW
		       || ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_CLONE
		       || ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_BITNOT
		       || ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_TYPECAST
		       || ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_ALT
		       || ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_LOGNOT ) )
		   || ( (pCur->nType & PH7_TK_KEYWORD) && ( SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_SELF
		     || SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_PARENT ) ) ) ){
			/* `[ 1 , 2 clone ;`, `[ 1 , 2 ! ;`, `[ 1 , 2 self ;`: a word or a prefix
			 * operator right after a whole element goes on with none of it, and
			 * php's parser stops on it, wanting the literal's closer */
			rc = PH7_GenSyntaxError(pGen,pCur,aNest[nNest-1] == '[' ? "\"]\"" : "\")\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && pCur->sData.nByte == 1 && pCur->sData.zString[0] == '?' ){
			aQuest[nNest-1]++;
		}else if( aNest[nNest-1] == '[' && (pCur->nType & PH7_TK_COLON) && pCur->sData.nByte == 1 ){
			if( aQuest[nNest-1] > 0 ){
				aQuest[nNest-1]--;
			}else if( (ExprTokenEndsOperand(&pCur[-1]) || (pCur[-1].nType & (PH7_TK_CSB|PH7_TK_RPAREN|PH7_TK_OSB|PH7_TK_COMMA)))
			       && !ExprColonOpensReturnTypeAt(pGen,pCur) ){
				/* `[ 1 : 2`: a `:` no `?` opened, after an element, is php's
				 * error at it, wanting the bracket's `]` (a closure's return
				 * type is its own: `[function (): int {`) */
				rc = PH7_GenSyntaxError(pGen,pCur,"\"]\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( aNest[nNest-1] != '{' && ( ExprLevelIsLiteral(pGen,apNestOpen[nNest-1])
		   || ( (apNestOpen[nNest-1]->nType & PH7_TK_LPAREN) && apNestOpen[nNest-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		     && (apNestOpen[nNest-1][-1].nType & PH7_TK_KEYWORD)
		     && SX_PTR_TO_INT(apNestOpen[nNest-1][-1].pUserData) == PH7_TKWRD_LIST ) ) ){
			/* An element of a literal is ONE `key => value` pair: a second `=>`
			 * is php's error, wanting the literal's closer (`[ "a" => $x => ;`)
			 * -- unless an arrow function or a `yield` before it owns one */
			if( pCur->nType & PH7_TK_COMMA ){
				aPair[nNest-1] = 0;
			}else if( ( (pCur->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_YIELD
			         && !(&pCur[1] < pStreamEnd && ExprYieldFromAt(pGen,&pCur[1])) )
			       || ( pCur->sData.nByte == 2 && SyStrnicmp(pCur->sData.zString,"fn",2) == 0
			         && PH7_ReservedWordKind(pCur) == PH7_RSV_FUNC ) ){
				aPair[nNest-1] |= 2;
			}else if( pCur->nType & PH7_TK_ARRAY_OP ){
				if( aPair[nNest-1] & 2 ){
					aPair[nNest-1] &= ~2;
				}else if( aPair[nNest-1] & 1 ){
					/* (wanting nothing right after the first: `"b" => =>`) */
					rc = PH7_GenSyntaxError(pGen,pCur,!ExprTokenEndsOperand(&pCur[-1]) ? 0
						: aNest[nNest-1] == '[' ? "\"]\"" : "\")\"");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}else{
					aPair[nNest-1] |= 1;
				}
			}
		}
		if( aNest[nNest-1] != '{' && (pCur[-1].nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_COMMA))
		 && (pCur->nType & (PH7_TK_OP|PH7_TK_EQUAL|PH7_TK_ARRAY_OP))
		 && (pCur->nType & (PH7_TK_COMMA|PH7_TK_LPAREN|PH7_TK_RPAREN|PH7_TK_OSB|PH7_TK_CSB|PH7_TK_AMPER)) == 0
		 && !PH7_ExprTokenOpensOperand(pCur) ){
			/* An operator with nothing on its left where an element or an argument
			 * opens (`[ = 1`, `[ f( 1, * 2`): php's parser stops on it, wanting the
			 * list's closer -- a call's only after a comma, a group's never */
			const SyToken *pLevel = apNestOpen[nNest-1];
			const char *zWant = "\"]\"";
			if( aNest[nNest-1] == '(' ){
				const SyToken *pWord = pLevel > (SyToken *)SySetBasePtr(pGen->pTokenSet) ? &pLevel[-1] : 0;
				if( pWord && (pWord->nType & PH7_TK_KEYWORD)
				 && ( SX_PTR_TO_INT(pWord->pUserData) == PH7_TKWRD_ARRAY || SX_PTR_TO_INT(pWord->pUserData) == PH7_TKWRD_LIST ) ){
					zWant = "\")\"";
				}else if( pWord && ExprTokenEndsOperand(pWord) && (pCur[-1].nType & PH7_TK_COMMA) ){
					zWant = "\")\"";
				}else{
					zWant = 0;
				}
			}
			rc = PH7_GenSyntaxError(pGen,pCur,zWant);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & PH7_TK_AMPER) && &pCur[1] < pStreamEnd
		 && ( (pCur[-1].nType & (PH7_TK_OSB|PH7_TK_COMMA|PH7_TK_ARRAY_OP))
		   || ((pCur[-1].nType & PH7_TK_LPAREN) && aNest[nNest-1] == '(') )
		 && ExprLevelIsLiteral(pGen,apNestOpen[nNest-1])
		 && PH7_ExprByRefOperandRefused(&pCur[1],pStreamEnd) ){
			/* `[ & function ( ;`: a by-reference entry is a variable, and php's
			 * parser names a token that opens none before it reads on */
			rc = PH7_GenSyntaxError(pGen,&pCur[1],0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] == '(' && (pCur->nType & PH7_TK_COMMA)
		 && ( ((pCur[-1].nType & PH7_TK_LPAREN) && &pCur[-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		       && ExprTokenEndsOperand(&pCur[-2]))
		   || ((pCur[-1].nType & PH7_TK_COMMA) && ExprTokenEndsOperand(&apNestOpen[nNest-1][-1])) ) ){
			/* `[ $a ( , 1 ;`: a call's argument that is nothing is php's error at
			 * its comma, wanting the list's `)` after an earlier comma */
			rc = PH7_GenSyntaxError(pGen,pCur,(pCur[-1].nType & PH7_TK_COMMA) ? "\")\"" : 0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_COMMA))
		 && (pCur[-1].nType & (PH7_TK_OP|PH7_TK_EQUAL))
		 && (pCur[-1].nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_COMMA|PH7_TK_RPAREN|PH7_TK_CSB)) == 0
		 && ( (pCur[-1].nType & PH7_TK_AMPER) == 0   /* (a binary `&` owes its operand too: `[ $x & ,`) */
		   || (&pCur[-1] > pOpen && ExprTokenEndsOperand(&pCur[-2])) )
		 && !ExprTokenEndsOperand(&pCur[-1])
		 && !( (pCur[-1].nType & PH7_TK_OP) && pCur[-1].pUserData
		    && ( ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_INCR
		      || ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_DECR ) ) ){
			/* `list ( , $b = )`: an operator still owed its operand, and php's
			 * parser names the closer standing in its place */
			rc = PH7_GenSyntaxError(pGen,pCur,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		/* A closure's, match's or anonymous class's body nests here too: its
		 * statements end in `;` and any `{` inside it opens a block. */
		if( pCur->nType & PH7_TK_CCB ){
			if( aNest[nNest-1] != '{' ){
				pBad = pCur;   /* the scanner's crossing: `[1 }` */
				break;
			}
			nNest--;
			continue;
		}
		if( (pCur->nType & PH7_TK_OCB)
		 && (aNest[nNest-1] == '{' || ExprBraceOpensBody(pCur,&pOpen[1])) ){
			aNestLine[nNest] = pCur->nLine;
			apNestOpen[nNest] = pCur;
			aPair[nNest] = 0;
			aQuest[nNest] = 0;
			aNest[nNest++] = '{';
			continue;
		}
		if( (pCur->nType & PH7_TK_SEMI) && aNest[nNest-1] == '{' ){
			continue;
		}
		if( (pCur->nType & PH7_TK_SEMI) && aNest[nNest-1] == '(' && nNest > 1 ){
			/* The `;` cuts a list nested in the literal short, and what php's
			 * parser wanted there is that list's: a closure's parameter list
			 * a variable (`[fn (;`), a call's argument opening on a reserved
			 * word the named argument's `:` (`[f( continue ;`). */
			const SyToken *pParen = apNestOpen[nNest-1];
			const SyToken *pWord = pParen > (SyToken *)SySetBasePtr(pGen->pTokenSet) ? &pParen[-1] : 0;
			const char *zWant = 0;
			if( pWord && (pWord->nType & PH7_TK_AMPER) && pWord > (SyToken *)SySetBasePtr(pGen->pTokenSet) ){
				pWord--;   /* `fn &(` */
			}
			if( pWord && PH7_ReservedWordKind(pWord) == PH7_RSV_FUNC
			 && (pCur[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) ){
				zWant = "variable";
			}else if( pWord && PH7_ReservedWordKind(pWord) == PH7_RSV_FUNC && ExprTokenEndsOperand(&pCur[-1]) ){
				zWant = "\")\"";   /* after a parameter (`[fn ($a ;`) */
			}else if( (pCur[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && PH7_ReservedWordKind(&pCur[-1]) != PH7_RSV_NONE
			 && (pCur[-2].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) && ExprInCallArguments(pGen,&pCur[-1]) ){
				/* (a bare `yield`/`exit` or a magic constant is an argument whole) */
				zWant = ( PH7_ReservedWordKind(&pCur[-1]) == PH7_RSV_OPERAND
				       || PH7_ReservedWordKind(&pCur[-1]) == PH7_RSV_MAGIC ) ? "\")\"" : "\":\"";
			}
			if( zWant ){
				rc = PH7_GenSyntaxError(pGen,pCur,zWant);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( aNest[nNest-1] != '{' && &pCur[-1] > pOpen && PH7_ReservedWordKind(&pCur[-1]) == PH7_RSV_PAREN
		 && (pCur->nType & PH7_TK_LPAREN) == 0
		 && !ExprTokenEndsOperand(&pCur[-2]) && (pCur[-2].nType & (PH7_TK_RPAREN|PH7_TK_CSB)) == 0   /* (after an element the word is stray) */
		 && !ExprWordParenIsTypeAt(pGen,apNestOpen[nNest-1],&pCur[-1]) ){
			/* `[ isset 1 ;`, `[ readonly class`: in an element these words are
			 * constructs (`readonly` a function's name), and php names what
			 * stands where their `(` was wanted (a group keyed there first) */
			rc = PH7_GenNameLookahead(pGen,pCur,"\"(\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( pCur->nType & (PH7_TK_SEMI|PH7_TK_OCB) ){
			break;
		}
		if( aNest[nNest-1] != '{' && PH7_ReservedWordKind(pCur) == PH7_RSV_FUNC && &pCur[1] < pStreamEnd
		 && !GenStateTokIsArrowOrDc(&pCur[-1])
		 && !ExprTokenEndsOperand(&pCur[-1]) && (pCur[-1].nType & (PH7_TK_RPAREN|PH7_TK_CSB)) == 0 ){   /* (after an element it is a stray word) */
			/* `[ function f ( ) {`: in an element the word opens a closure, and
			 * php names a name after it (or after its `&`) wanting the
			 * parameters' `(` -- a group keyed there included */
			SyToken *pParen = (pCur[1].nType & PH7_TK_AMPER) ? &pCur[2] : &pCur[1];
			if( pParen < pStreamEnd && (pParen->nType & PH7_TK_LPAREN) == 0 ){
				rc = PH7_GenSyntaxError(pGen,pParen,"\"(\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pParen < pStreamEnd && SySetUsed(&pGen->aTrivia) > 0
			 && PH7_GenAttrStrayAt(pGen,pParen,"\"(\"",&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( aNest[nNest-1] != '{' && &pCur[-1] > pOpen && (pCur->nType & PH7_TK_OP) && pCur->pUserData
		 && (pCur->nType & (PH7_TK_ID|PH7_TK_COLON)) == 0
		 && ((const ph7_expr_op *)pCur->pUserData)->iPrec >= 5
		 && ((const ph7_expr_op *)pCur->pUserData)->iOp != EXPR_OP_REF
		 && ((const ph7_expr_op *)pCur->pUserData)->iOp != EXPR_OP_COMMA
		 && ((const ph7_expr_op *)pCur->pUserData)->iOp != EXPR_OP_ADD
		 && ((const ph7_expr_op *)pCur->pUserData)->iOp != EXPR_OP_SUB
		 && (pCur[-1].nType & PH7_TK_OP) && pCur[-1].pUserData
		 && (pCur[-1].nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_COLON|PH7_TK_COMMA|PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_ARRAY_OP)) == 0
		 && !GenStateTokIsArrowOrDc(&pCur[-1]) && PH7_ReservedWordKind(&pCur[-1]) != PH7_RSV_NEW
		 && ((const ph7_expr_op *)pCur[-1].pUserData)->iOp != EXPR_OP_INCR
		 && ((const ph7_expr_op *)pCur[-1].pUserData)->iOp != EXPR_OP_DECR
		 && ( ((const ph7_expr_op *)pCur->pUserData)->iOp != EXPR_OP_BAND   /* (only `=` takes a `&`) */
		   || ((const ph7_expr_op *)pCur[-1].pUserData)->iOp != EXPR_OP_ASSIGN ) ){
			/* `[ $i < < 3`: an operator no operand opens, right after one that
			 * still owes its right side -- php's parser names it */
			rc = PH7_GenSyntaxError(pGen,pCur,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(pCur)
		 && (pCur[-1].nType & PH7_TK_NUM) && &pCur[-1] > pOpen ){
			/* `$a [ 0 -> ;`: a number takes no member operator, php's error at it
			 * wanting the level's closer (nothing in a group) */
			const SyToken *pLevel = apNestOpen[nNest-1];
			const char *zWant = aNest[nNest-1] == '[' ? "\"]\""
				: ( (pLevel > (SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprTokenEndsOperand(&pLevel[-1])) ? "\")\"" : 0 );
			rc = PH7_GenSyntaxError(pGen,pCur,zWant);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( nNest > 1 && aNest[nNest-1] == '[' && (pCur->nType & PH7_TK_COMMA)
		 && !ExprLevelIsLiteral(pGen,apNestOpen[nNest-1]) ){
			/* `[ $x [ , 1`: a subscript holds one expression, and php names a
			 * comma in it wanting its `]` */
			rc = PH7_GenSyntaxError(pGen,pCur,"\"]\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && PH7_ReservedWordKind(pCur) == PH7_RSV_STATIC && &pCur[1] < pStreamEnd
		 && !GenStateTokIsArrowOrDc(&pCur[1]) && PH7_ReservedWordKind(&pCur[1]) != PH7_RSV_FUNC
		 && !ExprFollowsNew(pGen,pCur) && !GenStateTokIsArrowOrDc(&pCur[-1])
		 && !ExprTokenEndsOperand(&pCur[-1])   /* (after an element it is a stray word) */
		 && !( (pCur[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) && ExprInCallArguments(pGen,pCur) ) ){
			/* `[ static $x ;`: the scope word reaches a value only through `::` */
			rc = PH7_GenSyntaxError(pGen,&pCur[1],"\"::\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & PH7_TK_ELLIPSIS) && &pCur[1] < pStreamEnd
		 && (pCur[1].nType & PH7_TK_COMMA) && (pCur[-1].nType & (PH7_TK_COMMA|PH7_TK_OSB|PH7_TK_LPAREN)) ){
			/* `[ 1 , ... , 2`: a spread of nothing, and php names the comma */
			rc = PH7_GenSyntaxError(pGen,&pCur[1],0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & PH7_TK_ELLIPSIS)
		 && (ExprTokenEndsOperand(&pCur[-1]) || (pCur[-1].nType & (PH7_TK_CSB|PH7_TK_RPAREN))) ){
			/* `[ $b ... ;`: after an element a `...` spreads nothing, and php
			 * names it wanting the list's closer (a call's `)`) */
			const SyToken *pLevel = apNestOpen[nNest-1];
			const char *zWant = aNest[nNest-1] == '[' ? "\"]\"" : 0;
			if( aNest[nNest-1] == '(' && pLevel > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && ( ExprTokenEndsOperand(&pLevel[-1])
			   || ( (pLevel[-1].nType & PH7_TK_KEYWORD)
			     && ( SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_ARRAY || SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_LIST ) ) ) ){
				zWant = "\")\"";
			}
			rc = PH7_GenSyntaxError(pGen,pCur,zWant);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{' && ExprTokenIsEnumKeyword(pGen,pCur,pStreamEnd) ){
			/* `[ enum E {`: no element opens on the enum keyword */
			const SyToken *pLevel = apNestOpen[nNest-1];
			const char *zWant = aNest[nNest-1] == '[' ? "\"]\"" : 0;
			if( aNest[nNest-1] == '(' && pLevel > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && (pLevel[-1].nType & PH7_TK_KEYWORD)
			 && ( SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_ARRAY || SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_LIST ) ){
				zWant = "\")\"";
			}
			rc = PH7_GenCompileError(pGen,E_PARSE,pCur->nLine,"syntax error, unexpected token \"enum\"%s%s",
				zWant ? ", expecting " : "",zWant ? zWant : "");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( aNest[nNest-1] != '{'
		 && ( (pCur->nType & (PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_DOLLAR))
		   || ((pCur->nType & (PH7_TK_ID|PH7_TK_OP|PH7_TK_KEYWORD)) == PH7_TK_ID) )
		 && (pCur[-1].nType & PH7_TK_KEYWORD) == 0 && ExprTokenEndsOperand(&pCur[-1]) ){
			/* An operand straight after another (`[1 2`, `[1 b`): no expression
			 * continues that way, so php's parser stops on it, ahead of any `;`
			 * or crossed closer further on. */
			break;
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & (PH7_TK_LPAREN|PH7_TK_OSB)) && (pCur[-1].nType & PH7_TK_NUM) ){
			break;   /* nor is a number a callee or subscripted (`[2 (`, `[2 [`) */
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & PH7_TK_OP) && pCur->pUserData
		 && ((const ph7_expr_op *)pCur->pUserData)->iPrec == 18
		 && ((const ph7_expr_op *)pCur->pUserData)->iOp != EXPR_OP_REF
		 && ExprTokenWritesNoVariable(pGen,pCur) ){
			break;   /* ...nor is a literal, a constant or a group written to (`[2, 3 =`) */
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & PH7_TK_KEYWORD) && (pCur->nType & PH7_TK_OP) == 0
		 && PH7_ReservedWordKind(pCur) != PH7_RSV_NONE
		 && (pCur[-1].nType & PH7_TK_KEYWORD) == 0 && ExprTokenEndsOperand(&pCur[-1])
		 && !( PH7_ReservedWordKind(&pCur[-1]) == PH7_RSV_PAREN && ExprFollowsNew(pGen,&pCur[-1]) )   /* (`new readonly class`) */
		 && !( ( (pCur->sData.nByte == sizeof("extends")-1 && SyStrnicmp(pCur->sData.zString,"extends",sizeof("extends")-1) == 0)
		      || (pCur->sData.nByte == sizeof("implements")-1 && SyStrnicmp(pCur->sData.zString,"implements",sizeof("implements")-1) == 0) )
		    && ExprAnonClassHeaderBefore(&pCur[-1],&pOpen[1]) )
		 && !( (pCur->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_USE
		    && ExprColonOpensReturnTypeAt(pGen,pCur) ) ){   /* (a closure's `use`, `function () use (`) */
			break;   /* ...nor a reserved word no operator is (`[2 global ;`) */
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & PH7_TK_KEYWORD)
		 && PH7_ReservedWordKind(pCur) == PH7_RSV_STRAY
		 && (pCur[-1].nType & (PH7_TK_OSB|PH7_TK_LPAREN|PH7_TK_COMMA))
		 && !( (pCur[-1].nType & PH7_TK_LPAREN) && ExprTokenEndsOperand(&pCur[-2]) ) ){
			/* A reserved word no element starts with (`[ continue ;`, `[1, if`):
			 * php's parser stops on it, ahead of the `;` -- `break` here leaves the
			 * token named below, wanting the closer of the level it stands in */
			break;
		}
		if( aNest[nNest-1] != '{' && (pCur->nType & PH7_TK_OP)
		 && ( GenStateTokIsArrowOrDc(pCur) )
		 && !ExprTokenEndsOperand(&pCur[-1]) && (pCur[-1].nType & (PH7_TK_KEYWORD|PH7_TK_DOLLAR)) == 0 ){
			pMember = pCur;   /* a member operator with no object (`[:: x`) */
			break;
		}
		if( aNest[nNest-1] != '{' && (pCur[-1].nType & PH7_TK_OP)
		 && ( (pCur[-1].sData.nByte == 2 && SyMemcmp(pCur[-1].sData.zString,"->",2) == 0)
		   || (pCur[-1].sData.nByte == 3 && SyMemcmp(pCur[-1].sData.zString,"?->",3) == 0) )
		 && (pCur->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_DOLLAR|PH7_TK_OCB)) == 0 ){
			/* `list ( $a , $b -> = `: an object operator wants the member's name,
			 * and php's parser names what stands there instead */
			rc = PH7_GenSyntaxError(pGen,pCur,"identifier or variable or \"{\" or \"$\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (pCur->nType & PH7_TK_ARRAY_OP) && nNest > 1 && aNest[nNest-1] == '('
		 && !( (apNestOpen[nNest-1][-1].nType & PH7_TK_KEYWORD)
		    && ( SX_PTR_TO_INT(apNestOpen[nNest-1][-1].pUserData) == PH7_TKWRD_ARRAY
		      || SX_PTR_TO_INT(apNestOpen[nNest-1][-1].pUserData) == PH7_TKWRD_LIST ) ) ){
			/* An `=>` inside a group or a call nested in the literal (`array( ( 1
			 * => 2 );`): no expression there takes it, and php's parser names it --
			 * wanting a call's `)` once an argument was read */
			pArrow = pCur;
			break;
		}
		if( (pCur->nType & PH7_TK_ARRAY_OP) && nNest > 1 && aNest[nNest-1] == '['
		 && ExprTokenEndsOperand(&apNestOpen[nNest-1][-1]) ){
			pArrow = pCur;   /* ...or a subscript (`[1, $b[2 => ]`), wanting its `]` */
			zArrowTail = "\"]\"";
			break;
		}
		if( (pCur->nType & PH7_TK_ARRAY_OP) && &pCur[1] < pStreamEnd
		 && ( (pCur[1].nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_COMMA|PH7_TK_EQUAL))
		   || ( (pCur[1].nType & PH7_TK_OP) && pCur[1].pUserData
		     && (pCur[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_AMPER|PH7_TK_LPAREN|PH7_TK_OSB)) == 0
		     && ((const ph7_expr_op *)pCur[1].pUserData)->iPrec > 4
		     && ((const ph7_expr_op *)pCur[1].pUserData)->iOp != EXPR_OP_ADD
		     && ((const ph7_expr_op *)pCur[1].pUserData)->iOp != EXPR_OP_SUB ) ) ){
			/* An entry's `=>` with no value after it (`[1, [2 => ]`, `[1 => = 2`,
			 * an operator no value opens with): php stops on the token in the
			 * value's place -- at a literal's own level only */
			SyToken *pLevel = apNestOpen[nNest-1];
			if( nNest == 1
			 || ( aNest[nNest-1] == '[' && !ExprTokenEndsOperand(&pLevel[-1]) )
			 || ( aNest[nNest-1] == '(' && (pLevel[-1].nType & PH7_TK_KEYWORD)
			   && ( SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_ARRAY
			     || SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_LIST ) ) ){
				pEmpty = &pCur[1];
				break;
			}
		}
		if( (pCur->nType & PH7_TK_COMMA) && nNest > 1 && aNest[nNest-1] == '(' ){
			/* A comma directly in a grouping paren nested in the literal (`[ ( $a
			 * , 1`): no callee before its `(`, and php's parser names the comma */
			const SyToken *pPrev = &apNestOpen[nNest-1][-1];
			if( (pPrev->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR
			                     |PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_DOLLAR)) == 0
			 || ((pPrev->nType & PH7_TK_OP) && (pPrev->nType & (PH7_TK_RPAREN|PH7_TK_CSB)) == 0
			    && (pPrev->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0) ){
				rc = PH7_GenSyntaxError(pGen,pCur,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( pCur->nType & (PH7_TK_LPAREN|PH7_TK_OSB) ){
			aNestLine[nNest] = pCur->nLine;
			apNestOpen[nNest] = pCur;
			aPair[nNest] = 0;
			aQuest[nNest] = 0;
			aNest[nNest++] = (pCur->nType & PH7_TK_LPAREN) ? '(' : '[';
		}else if( pCur->nType & (PH7_TK_RPAREN|PH7_TK_CSB) ){
			if( aNest[nNest-1] != ((pCur->nType & PH7_TK_RPAREN) ? '(' : '[') ){
				pBad = pCur;
				break;
			}
			if( (pCur->nType & PH7_TK_RPAREN) && aNest[nNest-1] != '{'
			 && (pCur[-1].nType & PH7_TK_LPAREN) && &pCur[-1] > pOpen
			 && !( (pCur[-2].nType & PH7_TK_AMPER) && PH7_ReservedWordKind(&pCur[-3]) == PH7_RSV_FUNC )   /* (`function &()`) */
			 && ( ExprParenWantsOperand(&pCur[-2])
			   || ( ( ((pCur[-2].nType & PH7_TK_KEYWORD) == 0 && !ExprTokenEndsOperand(&pCur[-2]))
			       || PH7_ReservedWordKind(&pCur[-2]) == PH7_RSV_PREFIX )   /* `print()`... */
			     && !( pCur[-2].sData.nByte == sizeof("clone")-1           /* ...not `clone()`, a call */
			        && SyStrnicmp(pCur[-2].sData.zString,"clone",sizeof("clone")-1) == 0 ) ) ) ){
				/* A `()` holding nothing (`[();`): php stops on its `)` */
				pEmpty = pCur;
				break;
			}
			if( (pCur->nType & PH7_TK_RPAREN) && nNest > 1 && &pCur[1] < pStreamEnd
			 && apNestOpen[nNest-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && (apNestOpen[nNest-1][-1].nType & PH7_TK_KEYWORD)
			 && SX_PTR_TO_INT(apNestOpen[nNest-1][-1].pUserData) == PH7_TKWRD_LIST
			 && (pCur[1].nType & (PH7_TK_COMMA|PH7_TK_ARRAY_OP|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_EQUAL)) == 0
			 && !((pCur[1].nType & PH7_TK_OP) && pCur[1].pUserData
			     && ((const ph7_expr_op *)pCur[1].pUserData)->iOp == EXPR_OP_ASSIGN) ){
				/* A nested list() closed inside the literal (`list ( $a , list ( $b ) (`):
				 * the token after it is php's error, wanting the enclosing list's
				 * closer -- a pair ends there */
				const SyToken *pOuter = apNestOpen[nNest-2];
				nNest--;
				rc = PH7_GenSyntaxError(pGen,&pCur[1],aNest[nNest-1] == '[' ? "\"]\""
					: (pOuter > (SyToken *)SySetBasePtr(pGen->pTokenSet) && (pOuter[-1].nType & PH7_TK_KEYWORD)
					   && ( SX_PTR_TO_INT(pOuter[-1].pUserData) == PH7_TKWRD_LIST
					     || SX_PTR_TO_INT(pOuter[-1].pUserData) == PH7_TKWRD_ARRAY )) ? "\")\"" : 0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			nNest--;
		}
	}
	if( pEmpty ){
		rc = PH7_GenSyntaxError(pGen,pEmpty,0);
	}else if( pArrow ){
		rc = PH7_GenSyntaxError(pGen,pArrow,zArrowTail ? zArrowTail : ExprArgumentTail(pGen,pArrow));
	}else if( pMember ){
		rc = PH7_GenSyntaxError(pGen,pMember,ExprNoNodeTail(pGen,pMember,0));
	}else if( pBad ){
		rc = SXRET_OK;
		if( rc == SXRET_OK ){
			rc = PH7_GenUnmatchedCloser(pGen,pBad);
		}
	}else if( pCur < pStreamEnd && nNest > 0 && nNest < (sxi32)sizeof(aNest) ){
		/* The parser met the statement's `;` or a `{` inside the literal: php
		 * names it, expecting the innermost list's closer once an element (or
		 * nothing, or a comma) has been read, and nothing after an operator. */
		const char *zTail = 0;
		SyToken *pLevel = apNestOpen[nNest-1];
		if( nNest == 1 || aNest[nNest-1] == '['
		 || ( pLevel > &pOpen[0] && (pLevel[-1].nType & PH7_TK_KEYWORD)
		   && ( SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_ARRAY
		     || SX_PTR_TO_INT(pLevel[-1].pUserData) == PH7_TKWRD_LIST ) ) ){
			/* A list's own level -- this one, or an `array(`/`list(`/`[` inside
			 * it: an element, a comma or nothing read so far leaves php wanting
			 * the closer. */
			if( (pCur[-1].nType & (PH7_TK_OSB|PH7_TK_LPAREN|PH7_TK_COMMA))
			 || (ExprTokenEndsOperand(&pCur[-1]) && !ExprYieldFromAt(pGen,&pCur[-1]))
			 || ( pCur[-1].sData.nByte == 2 && (pCur[-1].sData.zString[0] == '+' || pCur[-1].sData.zString[0] == '-')
			   && pCur[-1].sData.zString[1] == pCur[-1].sData.zString[0] && &pCur[-1] > pLevel
			   && (ExprTokenEndsOperand(&pCur[-2]) || (pCur[-2].nType & (PH7_TK_RPAREN|PH7_TK_CSB))) )   /* `$a ++` */
			 || PH7_ReservedWordKind(&pCur[-1]) == PH7_RSV_OPERAND   /* a bare `yield`, `exit` */
			 || ( (pCur[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
			   && ExprWordIsMemberOrVariableName(pGen,&pCur[-1]) ) ){   /* `A::class`, `$o->list` */
				zTail = aNest[nNest-1] == '[' ? "\"]\"" : "\")\"";
				if( ExprTokenEndsOperand(&pCur[-1]) || (pCur[-1].nType & PH7_TK_DOLLAR) ){
					/* ...but after a by-reference entry (`[ 1 => & $y ;`) php is
					 * still reading a variable, and wants it to go on */
					const SyToken *pBack;
					sxi32 iDepth = 0;
					for( pBack = &pCur[-1] ; pBack > pLevel ; pBack-- ){
						if( pBack->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
							iDepth++;
						}else if( pBack->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
							iDepth--;
						}else if( iDepth == 0 && (pBack->nType & (PH7_TK_COMMA|PH7_TK_ARRAY_OP)) ){
							break;
						}
					}
					if( iDepth == 0 && (pBack[1].nType & PH7_TK_AMPER) ){
						zTail = "\"->\" or \"?->\" or \"[\"";
					}
				}
			}
		}else{
			zTail = ExprArgumentTail(pGen,pCur);
		}
		if( (pCur[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pCur[-1]) && (pCur->nType & PH7_TK_OCB) == 0 ){
			/* right after `->`/`?->` php wanted the member's name (`[ "a $b" -> ;`);
			 * after `::` it names no expectation */
			zTail = pCur[-1].sData.zString[0] == ':' ? 0 : "identifier or variable or \"{\" or \"$\"";
		}
		rc = PH7_GenSyntaxError(pGen,pCur,zTail);
	}else if( nNest > 0 && nNest < (sxi32)sizeof(aNest) ){
		/* The input ended with the literal open. */
		sxu32 nOpenLine = aNestLine[nNest-1];
		if( pGen->nChunkEofLine > nOpenLine ){
			rc = PH7_GenCompileError(pGen,E_PARSE,pGen->nChunkEofLine,
				"Unclosed '%c' on line %u",aNest[nNest-1],nOpenLine);
		}else{
			rc = PH7_GenCompileError(pGen,E_PARSE,nOpenLine,"Unclosed '%c'",aNest[nNest-1]);
		}
	}else{
		rc = PH7_GenSyntaxError(pGen,0,0);
	}
	if( rc != SXERR_ABORT ){
		rc = SXERR_SYNTAX;
	}
	return rc;
}
/*
 * The ", expecting" tail php prints for a reserved word that opens no operand,
 * named itself: a position where an OPTIONAL element was just passed says what
 * would have closed it -- `[` (an empty array, an empty subscript) and an array
 * literal's comma want `]`, a bare `return`, `break` or `continue` wants `;`.
 */
static const char * ExprStrayWordTail(ph7_gen_state *pGen,const SyToken *pTok)
{
	const SyToken *pBase,*pCur;
	sxi32 iDepth = 0;
	if( pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pTok <= pBase || pTok > &pBase[SySetUsed(pGen->pTokenSet)] ){
		return 0;
	}
	if( pTok[-1].nType & PH7_TK_OSB ){
		return "\"]\"";
	}
	if( (pTok[-1].nType & PH7_TK_LPAREN) && &pTok[-1] > pBase && (pTok[-2].nType & PH7_TK_KEYWORD)
	 && ( SX_PTR_TO_INT(pTok[-2].pUserData) == PH7_TKWRD_ARRAY
	   || SX_PTR_TO_INT(pTok[-2].pUserData) == PH7_TKWRD_LIST ) ){
		return "\")\"";   /* an `array(`/`list(` may close at once (`array(*`) */
	}
	if( pTok[-1].nType & (PH7_TK_SEMI|PH7_TK_LPAREN) ){
		/* the start of a `for` clause, which may stay empty: its own closer */
		const SyToken *pBack;
		sxi32 iNest = 0;
		int nSemi = 0;
		for( pBack = &pTok[-1] ; pBack > pBase ; pBack-- ){
			if( pBack->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
				iNest++;
			}else if( pBack->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
				if( iNest-- == 0 ){
					if( (pBack->nType & PH7_TK_LPAREN) && (pBack[-1].nType & PH7_TK_KEYWORD)
					 && SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_FOR ){
						return nSemi < 2 ? "\";\"" : "\")\"";
					}
					break;
				}
			}else if( iNest == 0 && (pBack->nType & PH7_TK_SEMI) ){
				nSemi++;
			}
		}
	}
	if( (pTok[-1].nType & PH7_TK_KEYWORD)
	 && ( SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_RETURN
	   || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_BREAK
	   || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_CONTINUE ) ){
		return "\";\"";
	}
	if( (pTok[-1].nType & PH7_TK_COMMA) == 0 ){
		return 0;
	}
	for( pCur = &pTok[-2] ; pCur >= pBase ; pCur-- ){
		if( pCur->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( pCur->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth-- > 0 ){
				continue;
			}
			if( (pCur->nType & PH7_TK_LPAREN) && pCur > pBase ){
				/* A list that takes a trailing comma would have closed here: a call's
				 * arguments (an anonymous class's constructor's included), and
				 * isset/unset/array/list/exit/die. A `for` clause and clone() take
				 * none. */
				static const char * const azList[] = { "isset","unset","array","list","exit","die","class" };
				const SyToken *pPrev = &pCur[-1];
				sxu32 n;
				if( ExprAtArgumentStart(pGen,pTok) ){
					return "\")\"";
				}
				for( n = 0 ; n < SX_ARRAYSIZE(azList) ; n++ ){
					if( (pPrev->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && pPrev->sData.nByte == SyStrlen(azList[n])
					 && SyStrnicmp(pPrev->sData.zString,azList[n],pPrev->sData.nByte) == 0 ){
						return "\")\"";
					}
				}
				return 0;
			}
			return (pCur->nType & PH7_TK_OSB) ? "\"]\"" : 0;
		}else if( iDepth == 0 && (pCur->nType & PH7_TK_SEMI) ){
			return 0;
		}
	}
	return 0;
}
/* Whether the token before pTok is the `new` operator. */
static int ExprFollowsNew(ph7_gen_state *pGen,const SyToken *pTok)
{
	const SyToken *pBase;
	if( pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pTok <= pBase || pTok > &pBase[SySetUsed(pGen->pTokenSet)] ){
		return 0;
	}
	return (pTok[-1].nType & PH7_TK_OP) && pTok[-1].pUserData
		&& ((const ph7_expr_op *)pTok[-1].pUserData)->iOp == EXPR_OP_NEW;
}
/* Name the token after a reserved word as php's parser met it (PH7_GenNameLookahead). */
static sxi32 ExprNameNextToken(ph7_gen_state *pGen,SyToken *pNext,const char *zWant)
{
	/* (a `( )` holding nothing before it is php's error first: `( ) . ( array array`) */
	SyToken *pEmpty = PH7_GenEmptyGroupBefore(pGen,pNext ? pNext : PH7_ExprTokenInStream(pGen,pGen->pEnd));
	sxi32 rc;
	if( pEmpty == 0 && pGen->pExprSeen && SySetUsed(pGen->pExprSeen) > 0 ){
		/* (...and a body collected before it: `new class { use T } ( function f`) */
		rc = PH7_ExprProbeBodiesBefore(&(*pGen),(ph7_expr_node **)SySetBasePtr(pGen->pExprSeen),(sxi32)SySetUsed(pGen->pExprSeen));
		if( rc != SXRET_OK ){
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	rc = pEmpty ? PH7_GenSyntaxError(pGen,pEmpty,0) : PH7_GenNameLookahead(pGen,pNext,zWant);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * A nested `list` over [pFrom,pTo) of a list() or `[...] =` target with no `(`
 * after it (`list($a, list, $b)`): php's parser wants that `(` right there,
 * before it reads on. Names the token after the word; SXRET_OK when none.
 */
static sxi32 ExprBareNestedList(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pTo)
{
	SyToken *p;
	for( p = pFrom ; p < pTo ; p++ ){
		if( (p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB))
		 && !( p > pFrom && (p[-1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p[-1].pUserData) == PH7_TKWRD_LIST ) ){
			/* a bracket that is no nested level's -- a call's arguments, a
			 * subscript (`$b ( , list )`) -- holds no target: its own reading
			 * judges what is inside */
			SyToken *pClose;
			sxu32 nOpen = p->nType & PH7_TK_LPAREN ? PH7_TK_LPAREN : (p->nType & PH7_TK_OSB ? PH7_TK_OSB : PH7_TK_OCB);
			sxu32 nClose = nOpen == PH7_TK_LPAREN ? PH7_TK_RPAREN : (nOpen == PH7_TK_OSB ? PH7_TK_CSB : PH7_TK_CCB);
			PH7_DelimitNestedTokens(&p[1],pTo,nOpen,nClose,&pClose);
			p = pClose < pTo ? pClose : &pTo[-1];
			continue;
		}
		if( (p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_LIST
		 && PH7_ReservedWordKind(p) == PH7_RSV_PAREN
		 && !(p > pFrom && ((p[-1].nType & PH7_TK_DOLLAR) || GenStateTokIsArrowOrDc(&p[-1])
		                    || ExprTokenEndsOperand(&p[-1])))   /* `[$b list` is adjacency, named as such */
		 && !(&p[1] < pTo && (p[1].nType & (PH7_TK_LPAREN|PH7_TK_NSSEP|PH7_TK_COLON))) ){
			return ExprNameNextToken(&(*pGen),&p[1] < pGen->pEnd ? &p[1] : 0,"\"(\"");
		}
	}
	return SXRET_OK;
}
/*
 * A reserved word where php's grammar wants an OPERAND. Compiled as a constant
 * name it was `Undefined constant "abstract"` at run time, and `$x = print;`,
 * `$x = isset;`, `$x = list;` ran -- all source php refuses before it runs a
 * line. php names the word itself when it can open no operand at all, and
 * otherwise the token after it, with what that construct needed there: `(` for
 * array/list/isset/empty/eval/match/readonly/fn/function, a class for `new`,
 * any operand for print/include/require/clone/throw. At the start of a call's
 * argument every word but fn/function may still be a named-argument label, so
 * what it needed there is `:`.
 */
/*
 * TRUE when ExprReservedOperand refuses the word at pCur as a word that opens
 * no operand at all (`echo`, `case`, `public` ...), so that the expression's
 * collecting may stop there and judge what came before it first. Mirrors its
 * exceptions: a namespace path, an argument's start (a named argument's label
 * there, or the token after the word is what is named), `new class`.
 */
static int ExprReservedWordIsStray(ph7_gen_state *pGen,SyToken *pCur)
{
	SyToken *pNext = &pCur[1] < pGen->pEnd ? &pCur[1] : 0;
	if( PH7_ReservedWordKind(pCur) != PH7_RSV_STRAY
	 && !( !ExprWordIsMemberOrVariableName(pGen,pCur) && PH7_TokIsEnumKeyword(pCur,pGen->pEnd) ) ){
		return 0;
	}
	if( pNext && (pNext->nType & PH7_TK_NSSEP)
	 && pCur->sData.zString + pCur->sData.nByte == pNext->sData.zString ){
		return 0;   /* `default\A`: one name to php (`catch \A` is two tokens) */
	}
	if( ExprAtArgumentStart(pGen,pCur) ){
		return 0;   /* a named argument's label, or the token after it is named */
	}
	if( (pCur->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_CLASS ){
		return 0;   /* `new class` and the like: ExprReservedOperand's own to judge */
	}
	return 1;
}
static sxi32 ExprReservedOperand(ph7_gen_state *pGen,SyToken *pCur)
{
	SyToken *pNext = &pCur[1] < pGen->pEnd ? &pCur[1] : 0;
	const char *zWant = 0;
	int iKind = PH7_ReservedWordKind(pCur);
	int bOk;
	if( iKind == PH7_RSV_NONE && !ExprWordIsMemberOrVariableName(pGen,pCur)
	 && PH7_TokIsEnumKeyword(pCur,pGen->pEnd) ){
		iKind = PH7_RSV_STRAY;   /* `echo enum E`: php's T_ENUM opens no operand */
	}
	if( iKind == PH7_RSV_NONE || iKind == PH7_RSV_OPERAND || iKind == PH7_RSV_MAGIC ){
		return SXRET_OK;
	}
	if( pNext && (pNext->nType & PH7_TK_NSSEP)
	 && pCur->sData.zString + pCur->sData.nByte == pNext->sData.zString ){
		return SXRET_OK;   /* `namespace\f()`, `list\Item`: one name to php */
	}
	if( pNext && (pNext->nType & PH7_TK_COLON) && pCur->sData.nByte != sizeof("__halt_compiler")-1
	 && ExprAtArgumentStart(pGen,pCur) ){
		return SXRET_OK;   /* a named argument's label */
	}
	if( iKind == PH7_RSV_STRAY && (pCur->nType & PH7_TK_KEYWORD)
	 && SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_CLASS
	 && ( ExprFollowsNew(pGen,pCur)
	   || ( pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet)
	        && PH7_ReservedWordKind(&pCur[-1]) == PH7_RSV_PAREN && ExprFollowsNew(pGen,&pCur[-1]) ) ) ){
		return SXRET_OK;   /* `new class`, `new readonly class` */
	}
	switch( iKind ){
	case PH7_RSV_PAREN:
		if( pCur->sData.nByte == sizeof("readonly")-1 && ExprFollowsNew(pGen,pCur) ){
			/* `new readonly` is the head of an anonymous class: only `class` goes on. */
			bOk = pNext && (pNext->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pNext->pUserData) == PH7_TKWRD_CLASS;
			zWant = "\"class\"";
			if( !bOk ){
				return ExprNameNextToken(pGen,pNext,zWant);
			}
			return SXRET_OK;
		}
		bOk = pNext && (pNext->nType & PH7_TK_LPAREN);
		zWant = "\"(\"";
		break;
	case PH7_RSV_FUNC:
		bOk = pNext && (pNext->nType & (PH7_TK_LPAREN|PH7_TK_AMPER|PH7_TK_OP)) != 0
			&& ( (pNext->nType & (PH7_TK_LPAREN|PH7_TK_AMPER))
			     || (pNext->sData.nByte == 1 && pNext->sData.zString[0] == '&') );
		zWant = "\"(\"";
		/* Not a label either: fn and function head their own production. */
		if( !bOk ){
			return ExprNameNextToken(pGen,pNext,zWant);
		}
		if( (pNext->nType & PH7_TK_LPAREN) == 0
		 && !(&pNext[1] < pGen->pEnd && (pNext[1].nType & PH7_TK_LPAREN)) ){
			/* `fn & $x) =>`: the `&` returns by reference, and the parameter
			 * list's `(` still has to follow it */
			return ExprNameNextToken(pGen,&pNext[1] < pGen->pEnd ? &pNext[1] : 0,zWant);
		}
		return SXRET_OK;
	case PH7_RSV_NEW:
		bOk = pNext && ( (pNext->nType & (PH7_TK_KEYWORD|PH7_TK_DOLLAR|PH7_TK_LPAREN|PH7_TK_NSSEP|PH7_TK_FQNAME))
		                 || (pNext->nType & PH7_TK_ID) );
		if( bOk && (pNext->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pNext->pUserData) == PH7_TKWRD_NAMESPACE
		 && !(&pNext[1] < pGen->pEnd && (pNext[1].nType & PH7_TK_NSSEP)) ){
			/* `namespace` starts a class name only as `namespace\X`; alone it is
			 * the word php's grammar refuses after `new` (and an argument's `new`
			 * a named argument's label, whose `:` it wants) */
			bOk = 0;
		}
		zWant = "\"class\"";
		if( bOk ){
			/* php's grammar takes ANY run of abstract/final/readonly after `new` as
			 * an anonymous class's modifiers, and its parser action refuses each one
			 * as it is reduced -- before whatever follows the run is read, so
			 * `new final x;` is refused there too. Each refusal is a CompileError on
			 * the offending modifier's own line. A `readonly` before `(` is a name. */
			SyToken *pMod;
			int bReadonly = 0;
			const char *zBad = 0;
			for( pMod = pNext ; pMod < pGen->pEnd && zBad == 0 ; pMod++ ){
				if( (pMod->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pMod->pUserData) == PH7_TKWRD_ABSTRACT ){
					zBad = "Cannot use the abstract modifier on an anonymous class";
				}else if( (pMod->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pMod->pUserData) == PH7_TKWRD_FINAL ){
					zBad = "Cannot use the final modifier on an anonymous class";
				}else if( GenStateIsReadonly(pMod) && !(&pMod[1] < pGen->pEnd && (pMod[1].nType & PH7_TK_LPAREN)) ){
					if( bReadonly ){
						zBad = "Multiple readonly modifiers are not allowed";
					}
					bReadonly = 1;
				}else{
					break;
				}
			}
			if( zBad ){
				sxi32 rc;
				pGen->iFatalTrace = PH7_FATAL_TRACE_NONE;
				rc = PH7_GenCompileError(pGen,PH7_E_COMPILE_THROW,pMod[-1].nLine,"%s",zBad);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( bOk && PH7_ReservedWordKind(pNext) != PH7_RSV_NONE
		 && !(&pNext[1] < pGen->pEnd && (pNext[1].nType & PH7_TK_NSSEP) && GenStateTokensGlued(pNext,&pNext[1])) ){
			/* A class reference is a name, `static`, or an anonymous class: any
			 * other reserved word is refused AT the word, `new new` and `new and`
			 * included. */
			int iNext = PH7_ReservedWordKind(pNext);
			if( iNext != PH7_RSV_STATIC
			 && !(iNext == PH7_RSV_PAREN && pNext->sData.nByte == sizeof("readonly")-1)
			 && !((pNext->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pNext->pUserData) == PH7_TKWRD_CLASS) ){
				sxi32 rc = PH7_GenSyntaxError(pGen,pNext,zWant);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		break;
	case PH7_RSV_PREFIX:
		bOk = pNext && PH7_ExprTokenOpensOperand(pNext);
		break;
	case PH7_RSV_STATIC:
		/* `static::`, `static fn`, `new static`: only a call's argument asks --
		 * but a closure after it heads its own production wherever it stands
		 * (`static fn int`) */
		if( pNext && PH7_ReservedWordKind(pNext) == PH7_RSV_FUNC ){
			if( ExprFollowsNew(pGen,pCur) ){
				/* `new static fn`: the class is `static`, and the word stands
				 * beside it */
				sxi32 rc = PH7_GenSyntaxError(&(*pGen),pNext,ExprNoNodeTail(pGen,pNext,1));
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			return ExprReservedOperand(&(*pGen),pNext);
		}
		if( !ExprAtArgumentStart(pGen,pCur) ){
			return SXRET_OK;
		}
		bOk = pNext && ( (pNext->nType & PH7_TK_KEYWORD)
			|| ((pNext->nType & PH7_TK_OP) && pNext->sData.nByte == 2 && pNext->sData.zString[0] == ':') );
		break;
	default:
		bOk = 0;
		break;
	}
	if( bOk ){
		return SXRET_OK;
	}
	{
		sxi32 rc;
		if( pCur->sData.nByte == sizeof("__halt_compiler")-1 && ExprAtArgumentStart(pGen,pCur) ){
			/* The one reserved word php's grammar never takes as a label: named
			 * itself, and after an argument's comma what closes the list. */
			rc = PH7_GenSyntaxError(pGen,pCur,(pCur[-1].nType & PH7_TK_COMMA) ? "\")\"" : 0);
		}else if( ExprAtArgumentStart(pGen,pCur) ){
			return ExprNameNextToken(pGen,pNext,"\":\"");
		}else if( iKind == PH7_RSV_STRAY ){
			rc = PH7_GenSyntaxError(pGen,pCur,ExprStrayWordTail(pGen,pCur));
		}else if( zWant == 0 && iKind == PH7_RSV_PREFIX && PH7_GenOperandGroupRefused(pGen,pNext,&rc) ){
			/* `print #[A] ;`: the operand owed could only be a closure there */
		}else{
			return ExprNameNextToken(pGen,pNext,zWant);
		}
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
}
/*
 * The ", expecting" tail for a token no expression takes at all (a stray `=>`):
 * what the enclosing construct wanted there. After an operand (or an argument
 * list's comma) that is the argument list's `)`, a subscript's `]`, or the
 * statement's or literal's closer; with nothing before it, only a construct whose expression is optional
 * names one (`return =>` its `;`, `$a[=>` its `]`); after an operator, or
 * where an expression is required (`echo =>`, `f(=>`), nothing.
 */
/* Whether the `(` at pParen opens a closure's parameter list: `fn (`,
 * `function (`, their by-reference `&` between. */
static int ExprParenOpensParams(const SyToken *pBase,const SyToken *pParen)
{
	const SyToken *pWord = pParen > pBase ? &pParen[-1] : 0;
	if( pWord && (pWord->nType & PH7_TK_AMPER) && pWord > pBase ){
		pWord--;
	}
	return pWord && PH7_ReservedWordKind(pWord) == PH7_RSV_FUNC;
}
static const char * ExprNoNodeTail(ph7_gen_state *pGen,SyToken *pTok,int iLastWasTerm)
{
	SyToken *pBase,*pBack;
	const char *zTail;
	sxi32 iDepth = 0;
	if( pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pTok <= pBase ){
		return 0;
	}
	zTail = ExprArgumentTail(pGen,pTok);   /* an operand or a comma before it */
	if( zTail ){
		return zTail;
	}
	if( iLastWasTerm && ExprYieldFromAt(pGen,&pTok[-1]) ){
		iLastWasTerm = 0;   /* `from` ends no operand: `yield from` still wants one */
	}
	if( iLastWasTerm ){
		/* the enclosing construct's closer, below -- or an argument list's, after
		 * an operand its token does not show (a bare `yield`) */
		if( ExprInCallArguments(pGen,pTok) || ExprInIssetArguments(pGen,pTok) ){
			return "\")\"";
		}
	}else if( ExprYieldFromAt(pGen,&pTok[-1]) ){
		return 0;   /* `yield from` still wants its operand (`return yield from ->`) */
	}else if( pTok[-1].nType & PH7_TK_OSB ){
		return "\"]\"";
	}else if( (pTok[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pTok[-1]) ){
		/* right after `->`/`?->` php wants the member's name (`$a -> =>`); after
		 * `::` it names no expectation */
		return pTok[-1].sData.zString[0] == ':' ? 0 : "identifier or variable or \"{\" or \"$\"";
	}else if( (pTok[-1].nType & PH7_TK_LPAREN) && &pTok[-1] > pBase && (pTok[-2].nType & PH7_TK_KEYWORD)
	       && SX_PTR_TO_INT(pTok[-2].pUserData) == PH7_TKWRD_FOR ){
		return "\";\"";   /* a `for`'s first clause, which may stay empty (`for ({`) */
	}else if( (pTok[-1].nType & PH7_TK_LPAREN) && &pTok[-1] > pBase && (pTok[-2].nType & PH7_TK_KEYWORD)
	       && ( SX_PTR_TO_INT(pTok[-2].pUserData) == PH7_TKWRD_ARRAY
	         || SX_PTR_TO_INT(pTok[-2].pUserData) == PH7_TKWRD_LIST ) ){
		return "\")\"";   /* an `array(`/`list(` may stay empty (`array({`) */
	}else if( (pTok[-1].nType & PH7_TK_LPAREN) && ExprParenOpensParams(pBase,&pTok[-1]) ){
		return "variable";   /* a closure's parameter list (`f(fn (;`) */
	}else if( (pTok[-1].nType & PH7_TK_COMMA) == 0
	       && (pTok[-1].nType & (PH7_TK_OP|PH7_TK_LPAREN|PH7_TK_EQUAL|PH7_TK_COLON|PH7_TK_ARRAY_OP)) ){
		/* after an operator, or an entry's `=>` that still wants its value (a
		 * comma is an operator too in this lexer, but a list's comma leaves the
		 * list's closer wanted, below) */
		return 0;
	}
	for( pBack = &pTok[-1] ; pBack >= pBase ; pBack-- ){
		if( pBack->nType & (PH7_TK_RPAREN|PH7_TK_CSB) ){
			iDepth++;
		}else if( pBack->nType & (PH7_TK_LPAREN|PH7_TK_OSB) ){
			if( iDepth-- == 0 ){
				if( pBack->nType & PH7_TK_OSB ){
					return "\"]\"";
				}
				if( iLastWasTerm && pBack > pBase && (pBack[-1].nType & PH7_TK_KEYWORD)
				 && SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_FOR ){
					/* a `for` clause: its first two want their `;`, the last the `)` */
					const SyToken *pSemi;
					int nSemi = 0;
					for( pSemi = &pBack[1] ; pSemi < pTok ; pSemi++ ){
						if( pSemi->nType & PH7_TK_SEMI ){
							nSemi++;
						}
					}
					return nSemi < 2 ? "\";\"" : "\")\"";
				}
				if( ExprParenOpensParams(pBase,pBack) && ((pTok[-1].nType & PH7_TK_COMMA) || iLastWasTerm) ){
					/* a closure's parameter list: another parameter after a comma
					 * (`fn ($a, ;`), the list's `)` after one (`fn ($a ;`) */
					return iLastWasTerm ? "\")\"" : "variable";
				}
				if( iLastWasTerm && pBack > pBase && (pBack[-1].nType & PH7_TK_KEYWORD)
				 && SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_UNSET ){
					/* an `unset(` element is a `variable`: after one, php wants
					 * a dereference */
					return "\"->\" or \"?->\" or \"[\"";
				}
				/* an `array(`/`list(` literal's list wants its `)` after an element,
				 * or after a comma, a trailing one being allowed */
				return ( (iLastWasTerm || (pTok[-1].nType & PH7_TK_COMMA)) && pBack > pBase && (pBack[-1].nType & PH7_TK_KEYWORD)
					&& ( SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_ARRAY
					  || SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_LIST ) ) ? "\")\"" : 0;
			}
		}else if( iDepth == 0 && (pBack->nType & PH7_TK_OCB) && pBack > pBase
		       && ( (pBack[-1].nType & PH7_TK_DOLLAR)
		         || ((pBack[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pBack[-1])) ) ){
			/* a member's or a variable's name in braces (`$a -> { b ;`): what it
			 * holds is an expression of its own, wanting nothing of the
			 * statement's */
			return 0;
		}else if( iDepth == 0 && (pBack->nType & PH7_TK_CCB) ){
			/* a body inside the expression -- a closure's, a match's -- is stepped
			 * over (`$a[function () {} (`); any other brace ends the walk */
			const SyToken *pOpen = pBack;
			sxi32 nBrace = 0;
			for( ; pOpen >= pBase ; pOpen-- ){
				if( pOpen->nType & PH7_TK_CCB ){
					nBrace++;
				}else if( (pOpen->nType & PH7_TK_OCB) && --nBrace == 0 ){
					break;
				}
			}
			if( pOpen < pBase || !ExprBraceOpensBody(pOpen,pBase) ){
				break;
			}
			pBack = (SyToken *)pOpen;
		}else if( iDepth == 0 && (pBack->nType & (PH7_TK_SEMI|PH7_TK_OCB)) ){
			break;
		}
	}
	zTail = ExprStrayCloser(pGen);
	if( !iLastWasTerm && zTail && (SyStrlen(zTail) != sizeof("\";\"")-1 || zTail[1] == '}') ){
		/* a list of closers: its first element is still wanted; and a match arm's
		 * result (closed by the `}`) is no optional expression */
		zTail = 0;
	}
	return zTail;
}
/* `clone`, `exit` and `die` are functions in php 8.4+: `clone(...)` is a
 * first-class callable like any other. */
static int ExprWordIsFunctionNow(const SyToken *pWord)
{
	return (pWord->sData.nByte == 5 && SyStrnicmp(pWord->sData.zString,"clone",5) == 0)
		|| (pWord->sData.nByte == 4 && SyStrnicmp(pWord->sData.zString,"exit",4) == 0)
		|| (pWord->sData.nByte == 3 && SyStrnicmp(pWord->sData.zString,"die",3) == 0);
}
/*
 * Can a `...` stand at pTok? Only where an element of a call's argument list
 * (`f(...$a)`, `new class(...$a)`, `exit(...)`, `clone(...)`) or of an array
 * literal (`[...$a]`, `array(...$a)`) opens -- the innermost bracket open before
 * it says which list it is in.
 */
static int ExprSpreadAllowed(ph7_gen_state *pGen,const SyToken *pTok)
{
	const SyToken *pBase,*pOpen;
	sxi32 iDepth = 0;
	if( pGen->pTokenSet == 0 ){
		return 1;
	}
	pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pTok <= pBase || pTok > &pBase[SySetUsed(pGen->pTokenSet)] ){
		return 1;   /* a substream: judged where it was cut from */
	}
	if( (pTok[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA|PH7_TK_OSB)) == 0 ){
		return 0;
	}
	for( pOpen = &pTok[-1] ; pOpen >= pBase ; pOpen-- ){
		if( pOpen->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( (pOpen->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) && iDepth-- == 0 ){
			break;
		}else if( iDepth == 0 && (pOpen->nType & PH7_TK_SEMI) ){
			return 0;
		}
	}
	if( pOpen < pBase ){
		return 0;
	}
	if( pOpen->nType & PH7_TK_OSB ){
		/* a literal's `[`, not a subscript's */
		return pOpen == pBase || !ExprTokenEndsOperand(&pOpen[-1]);
	}
	if( (pOpen->nType & PH7_TK_LPAREN) == 0 ){
		return 0;
	}
	if( (pOpen > pBase && ExprTokenEndsOperand(&pOpen[-1])) || ExprInCallArguments(pGen,pTok) ){
		return 1;   /* a callee before the `(`: any operand (`"strlen"(...$a)`) */
	}
	if( pOpen > pBase && (pOpen[-1].nType & (PH7_TK_KEYWORD|PH7_TK_ID)) ){
		const SyToken *pWord = &pOpen[-1];
		static const char * const azCallish[] = { "array", "list", "class", "exit", "die", "clone" };
		sxu32 i;
		for( i = 0 ; i < SX_ARRAYSIZE(azCallish) ; ++i ){
			if( pWord->sData.nByte == SyStrlen(azCallish[i])
			 && SyStrnicmp(pWord->sData.zString,azCallish[i],pWord->sData.nByte) == 0 ){
				return 1;
			}
		}
	}
	return 0;
}
/* Is the word at pWord a variable's or a member's name (`$callable`, `$o->list`,
 * `C::new`), where a reserved word is a name like any other? */
static int ExprWordIsMemberOrVariableName(ph7_gen_state *pGen,const SyToken *pWord)
{
	const SyToken *pPrev;
	if( pGen->pTokenSet == 0 || pWord <= (const SyToken *)SySetBasePtr(pGen->pTokenSet) ){
		return 0;
	}
	pPrev = &pWord[-1];
	if( pPrev->nType & PH7_TK_DOLLAR ){
		return 1;
	}
	return (pPrev->nType & PH7_TK_OP) && pPrev->sData.nByte >= 2
		&& ( (pPrev->sData.nByte == 2 && (SyMemcmp(pPrev->sData.zString,"->",2) == 0 || SyMemcmp(pPrev->sData.zString,"::",2) == 0))
		  || (pPrev->sData.nByte == 3 && SyMemcmp(pPrev->sData.zString,"?->",3) == 0) );
}
/*
 * Whether the `=>` at pArrow is an arrow function's (`fn ($x) =>`, `fn &(): int
 * =>`): its parameter list's `)` -- past a return type -- closes one `fn` opens.
 */
static int ExprArrowOpensFnBody(const SyToken *pBase,const SyToken *pArrow)
{
	const SyToken *p = &pArrow[-1];
	sxi32 iDepth;
	if( p >= pBase && (p->nType & PH7_TK_RPAREN) == 0 ){
		/* a return type: its names and `?`/`|`/`&`/groups back to the `:` */
		while( p >= pBase && ( (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP|PH7_TK_AMPER|PH7_TK_LPAREN|PH7_TK_RPAREN))
		 || ((p->nType & PH7_TK_OP) && p->sData.nByte == 1 && (p->sData.zString[0] == '?' || p->sData.zString[0] == '|')) ) ){
			p--;
		}
		if( p < pBase || (p->nType & PH7_TK_COLON) == 0 ){
			return 0;
		}
		p--;
	}
	if( p < pBase || (p->nType & PH7_TK_RPAREN) == 0 ){
		return 0;
	}
	for( iDepth = 0 ; p >= pBase ; p-- ){
		if( p->nType & PH7_TK_RPAREN ){
			iDepth++;
		}else if( (p->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
			break;
		}
	}
	if( p <= pBase ){
		return 0;
	}
	p--;
	if( (p->nType & PH7_TK_AMPER) && p > pBase ){
		p--;   /* `fn &(` */
	}
	return (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && p->sData.nByte == sizeof("fn")-1
		&& SyStrnicmp(p->sData.zString,"fn",sizeof("fn")-1) == 0;
}
/*
 * Whether a `&` opening an operand at pAmp takes a reference php's grammar
 * knows: after `=` (`=&`), an entry's `=>`, foreach's `as`, or as an entry
 * of an array or list literal (`[&$a]`, `array(&$a)`, `list(, &$b)`). Any
 * other operand opening on it (`echo &$a`, `if (&$a)`) is php's parse error
 * at the `&`. A call's argument (`f(&$a)`) is refused elsewhere.
 */
static int ExprAmpOpensReference(ph7_gen_state *pGen,const SyToken *pAmp)
{
	const SyToken *pBase,*pPrev,*pBack;
	sxi32 iDepth = 0;
	if( pGen->pTokenSet == 0 || pAmp <= (const SyToken *)SySetBasePtr(pGen->pTokenSet) ){
		return 0;
	}
	pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	pPrev = &pAmp[-1];
	if( (pPrev->nType & PH7_TK_ARRAY_OP) && ExprArrowOpensFnBody(pBase,pPrev) ){
		return 0;   /* `fn() => &$x`: an arrow function's body is no reference */
	}
	if( pPrev->nType & PH7_TK_OSB ){
		/* (a literal's `[`, not a subscript's: `$r[& $a]` takes no reference) */
		return ExprLevelIsLiteral(pGen,pPrev);
	}
	if( pPrev->nType & (PH7_TK_EQUAL|PH7_TK_ARRAY_OP) ){
		return 1;
	}
	if( (pPrev->nType & PH7_TK_OP) && pPrev->pUserData
	 && ((const ph7_expr_op *)pPrev->pUserData)->iOp == EXPR_OP_ASSIGN ){
		return 1;
	}
	if( (pPrev->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPrev->pUserData) == PH7_TKWRD_AS ){
		return 1;
	}
	if( (pPrev->nType & (PH7_TK_COMMA|PH7_TK_LPAREN)) == 0 ){
		return 0;
	}
	/* An entry's `,` or the literal's own `(`: which literal is the innermost
	 * bracket open before the `&` */
	for( pBack = pPrev ; pBack >= pBase ; pBack-- ){
		if( pBack->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( pBack->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth-- == 0 ){
				if( pBack->nType & PH7_TK_OSB ){
					return ExprLevelIsLiteral(pGen,pBack);
				}
				return (pBack->nType & PH7_TK_LPAREN) && pBack > pBase && (pBack[-1].nType & PH7_TK_KEYWORD)
					&& ( SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_ARRAY
					  || SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_LIST );
			}
		}else if( iDepth == 0 && (pBack->nType & PH7_TK_SEMI) ){
			return 0;
		}
	}
	return 0;
}
/*
 * Whether pColon is a `:` no ternary `?` before it at its own level opened
 * (`$c : ? 1`): php's parser stops on that colon, before anything after it.
 * The walk back ends at the bracket that opens the level, or a `;`/`,` there.
 */
static int ExprColonIsStray(ph7_gen_state *pGen,const SyToken *pColon)
{
	const SyToken *pBase,*p;
	sxi32 iDepth = 0, nQ = 0, nC = 0;
	if( pColon == 0 || (pColon->nType & PH7_TK_COLON) == 0 || pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( &pColon[-1] > pBase && (pColon[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
	 && (pColon[-2].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) ){
		return 0;   /* a named argument's label (`f(a: * 1)`) */
	}
	for( p = &pColon[-1] ; p >= pBase ; p-- ){
		if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth-- == 0 ){
				break;
			}
		}else if( iDepth == 0 && (p->nType & (PH7_TK_SEMI|PH7_TK_COMMA)) ){
			break;
		}else if( iDepth == 0 && (p->nType & PH7_TK_COLON) ){
			nC++;
		}else if( iDepth == 0 && (p->nType & PH7_TK_OP) && p->pUserData
		       && ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_QUESTY ){
			/* (a parameter's nullable type is no ternary: `? string $b = null :`) */
			const SyToken *q = &p[1];
			while( q < pColon && (q->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP)) ){
				q++;
			}
			if( !( q > &p[1] && q < pColon && (q->nType & (PH7_TK_DOLLAR|PH7_TK_AMPER|PH7_TK_ELLIPSIS)) ) ){
				nQ++;
			}
		}
	}
	return nQ <= nC;
}
/*
 * Whether the last node extracted so far is a `:` no ternary `?` before it at
 * its own level opened (`f() : function {`). Walks the expression's own nodes,
 * where a closure is one term and a `?` is its own operator: a `case`'s or a
 * label's colon before the expression, or a closure's return type, is none.
 */
static int ExprSeenColonIsStray(SySet *pSeen,const SyToken *pColon)
{
	ph7_expr_node **apNode;
	sxi32 j, n, iDepth = 0, nQ = 0, nC = 0;
	if( pSeen == 0 || (n = (sxi32)SySetUsed(pSeen)) < 1 ){
		return 0;
	}
	apNode = (ph7_expr_node **)SySetBasePtr(pSeen);
	if( apNode[n-1]->pStart != pColon || apNode[n-1]->pOp ){
		return 0;
	}
	if( n >= 2 && apNode[n-2]->pOp == 0 && (apNode[n-2]->pStart->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
	 && (n == 2 || (apNode[n-3]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_COMMA))) ){
		return 0;   /* a named argument's label (`f(a: function {`) */
	}
	for( j = n - 2 ; j >= 0 ; j-- ){
		const ph7_expr_node *pNode = apNode[j];
		if( (pNode->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) && pNode->pOp == 0 ){
			iDepth++;
		}else if( (pNode->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB))
		 && pNode->xCode != PH7_CompileShortArray && pNode->xCode != PH7_CompileShortList ){
			if( iDepth-- == 0 ){
				break;
			}
		}else if( iDepth == 0 && (pNode->pStart->nType & PH7_TK_COMMA) ){
			break;
		}else if( iDepth == 0 && pNode->pOp && pNode->pOp->iOp == EXPR_OP_QUESTY ){
			nQ++;
		}else if( iDepth == 0 && pNode->pOp == 0 && (pNode->pStart->nType & PH7_TK_COLON) ){
			nC++;
		}
	}
	return nQ <= nC;
}
static sxi32 ExprExtractNode(ph7_gen_state *pGen,ph7_expr_node **ppNode,int iLastWasTerm,int bAfterMemberOp)
{
	SySet *pSeen;
	ph7_expr_node *pNode;
	SyToken *pCur;
	sxi32 rc;
	/* Allocate a new node */
	pNode = (ph7_expr_node *)SyMemBackendPoolAlloc(&pGen->pVm->sAllocator,sizeof(ph7_expr_node));
	if( pNode == 0 ){
		/* If the supplied memory subsystem is so sick that we are unable to allocate
		 * a tiny chunk of memory, there is no much we can do here.
		 */
		return SXERR_MEM;
	}
	/* Zero the structure */
	SyZero(pNode,sizeof(ph7_expr_node));
	SySetInit(&pNode->aNodeArgs,&pGen->pVm->sAllocator,sizeof(ph7_expr_node **));
	/* Point to the head of the token stream */
	pCur = pNode->pStart = pGen->pIn;
	pSeen = pGen->pExprSeen;   /* (a probe below may extract an expression of its own) */
	if( bAfterMemberOp && PH7_TokIsHaltCompiler(pCur) && pGen->pTokenSet
	 && pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet) && (pCur[-1].nType & PH7_TK_OP) && pCur[-1].pUserData
	 && ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_DC ){
		/* `C::__halt_compiler`: the one word no `::` member is called (after
		 * `->` php's scanner reads a plain name) */
		rc = PH7_GenSyntaxError(pGen,pCur,0);
		SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( !bAfterMemberOp && pGen->pTokenSet && pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && PH7_ExprTokenInStream(pGen,pCur) == pCur
	 && (pCur[-1].nType & PH7_TK_OP) && pCur[-1].pUserData
	 && ( ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_INCR
	   || ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_DECR )
	 && !ExprTokenIsPostfixStep(pGen,&pCur[-1]) ){
		/* After a PREFIX `++`/`--` php's grammar takes a variable only: a word no
		 * variable opens with is named before anything after it (`-- function $j`,
		 * `-- list $j`), as is a number; a `static` closure wants the `::` */
		sxu32 nKw = (pCur->nType & PH7_TK_KEYWORD) ? (sxu32)SX_PTR_TO_INT(pCur->pUserData) : 0;
		SyToken *pBad = 0;
		const char *zWant = 0;
		if( nKw == PH7_TKWRD_FUNCTION || nKw == PH7_TKWRD_FN || nKw == PH7_TKWRD_LIST || nKw == PH7_TKWRD_MATCH
		 || nKw == PH7_TKWRD_ISSET || nKw == PH7_TKWRD_EMPTY || nKw == PH7_TKWRD_EXIT || nKw == PH7_TKWRD_DIE
		 || (pCur->nType & PH7_TK_NUM) ){
			pBad = pCur;
		}else if( nKw == PH7_TKWRD_STATIC && &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_KEYWORD)
		 && ( SX_PTR_TO_INT(pCur[1].pUserData) == PH7_TKWRD_FUNCTION || SX_PTR_TO_INT(pCur[1].pUserData) == PH7_TKWRD_FN ) ){
			pBad = &pCur[1];
			zWant = "\"::\"";
		}
		if( pBad ){
			rc = PH7_GenSyntaxError(pGen,pBad,zWant);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( (pCur->nType & PH7_TK_NUM) && (pCur->nType & PH7_TK_UNTERM) ){
		/* `08`: the octal literal php's scanner refuses (the lexer marks it) */
		rc = PH7_GenCompileError(pGen,E_PARSE,pCur->nLine,"Invalid numeric literal");
		SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( !bAfterMemberOp
	 /* (the word after it may stand past this slice: `foreach (enum as $v)`) */
	 && ExprTokenIsEnumKeyword(pGen,pCur,&((SyToken *)SySetBasePtr(pGen->pTokenSet))[SySetUsed(pGen->pTokenSet)])
	 /* ...and after a whole operand it is a stray like any word there, which the
	  * generic refusal names with what the operand's context wanted (`echo $a
	  * enum b` wants its "," or ";") */
	 && !(pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprTokenEndsOperand(&pCur[-1])) ){
		/* `$x = enum E;`: php's scanner reads `enum` before a name as the enum
		 * declaration's keyword, which no expression takes (a closer it refused
		 * earlier, `) enum E {}`, never let the parser get that far) */
		const char *zTail = ExprStrayWordTail(pGen,pCur);
		if( PH7_GenCloserRefused(pGen,pCur) ){
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return PH7_GenUnmatchedCloser(pGen,pCur);
		}
		rc = PH7_GenCompileError(pGen,E_PARSE,pCur->nLine,"syntax error, unexpected token \"enum\"%s%s",
			zTail ? ", expecting " : "",zTail ? zTail : "");
		SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( !bAfterMemberOp && PH7_ExprTokenInStream(pGen,pCur) == pCur
	 && &pCur[-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet) && &pCur[1] <= pGen->pEnd
	 && (PH7_ReservedWordKind(pCur) != PH7_RSV_NONE || (pCur->nType & PH7_TK_NUM))
	 && ( ( (pCur[-1].nType & PH7_TK_OP) && pCur[-1].pUserData
	     && ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_REF )
	   || ( (pCur[-1].nType & PH7_TK_AMPER) && &pCur[-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet)
	     && (pCur[-2].nType & PH7_TK_EQUAL) ) ) ){
		/* `$s = & function`: a reference's source is a variable, and php names
		 * a word (or a number) opening none before it reads on (`static`
		 * reaches one only through `::`) */
		SyToken *pBad = 0;
		const char *zWant = 0;
		if( PH7_ExprByRefOperandRefused(pCur,pGen->pEnd) ){
			pBad = pCur;
		}else if( PH7_ReservedWordKind(pCur) == PH7_RSV_STATIC && !(&pCur[1] < pGen->pEnd && GenStateTokIsArrowOrDc(&pCur[1])) ){
			pBad = &pCur[1] < pGen->pEnd ? &pCur[1] : 0;
			zWant = "\"::\"";
		}
		if( pBad || zWant ){
			rc = PH7_GenSyntaxError(pGen,pBad,zWant);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( !bAfterMemberOp && (pCur->nType & PH7_TK_OSB) && PH7_ExprTokenInStream(pGen,pCur) == pCur
	 && pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet) && (pCur[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_FQNAME)) ){
		/* `new E [ ( )`: a class NAME takes no subscript, php's error at the `[`
		 * before it reads into it (`new $e[0]` names a class by a variable) */
		SyToken *pName = &pCur[-1];
		while( pName > &((SyToken *)SySetBasePtr(pGen->pTokenSet))[1] && (pName[-1].nType & PH7_TK_NSSEP) ){
			pName--;
			if( pName[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
				pName--;
			}
		}
		if( ExprFollowsNew(pGen,pName) && (pName->nType & PH7_TK_MEMBER_NAME) == 0 ){
			rc = PH7_GenSyntaxError(pGen,pCur,ExprNoNodeTail(pGen,pCur,1));
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( !bAfterMemberOp && (pCur->nType & (PH7_TK_LPAREN|PH7_TK_OSB)) && PH7_ExprTokenInStream(pGen,pCur) == pCur
	 && pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet) && (pCur[-1].nType & PH7_TK_RPAREN) ){
		/* `isset ( $a ) ( unset ;`: a construct's result takes no call and no
		 * subscript, php's error at the bracket before it reads into it */
		SyToken *pOpen;
		sxi32 iDepth = 0;
		for( pOpen = &pCur[-1] ; pOpen > (SyToken *)SySetBasePtr(pGen->pTokenSet) ; pOpen-- ){
			if( pOpen->nType & PH7_TK_RPAREN ){
				iDepth++;
			}else if( (pOpen->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
				break;
			}
		}
		if( iDepth == 0 && pOpen > (SyToken *)SySetBasePtr(pGen->pTokenSet) && (pOpen[-1].nType & PH7_TK_KEYWORD)
		 && ( SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_ISSET || SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_EMPTY
		   || SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_EVAL )
		 && !( &pOpen[-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet) && GenStateTokIsArrowOrDc(&pOpen[-2]) ) ){
			rc = PH7_GenSyntaxError(pGen,pCur,ExprNoNodeTail(pGen,pCur,1));
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( !bAfterMemberOp && (pCur->nType & PH7_TK_OP) && pCur->pUserData
	 && ( ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_INCR || ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_DECR )
	 && PH7_ExprTokenInStream(pGen,pCur) == pCur && &pCur[-2] >= (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && (pCur[-1].nType & PH7_TK_OP) && pCur[-1].pUserData
	 && ( ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_INCR || ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_DECR )
	 && ( ExprTokenEndsOperand(&pCur[-2]) || (pCur[-2].nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ) ){
		/* `$i ++ ++ ::`: a step right after a postfix one is php's error the
		 * moment it is read -- an increment's result is no variable */
		rc = PH7_GenSyntaxError(pGen,pCur,ExprNoNodeTail(pGen,pCur,1));
		SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( !bAfterMemberOp && iLastWasTerm && (pCur->nType & PH7_TK_OP) && pCur->pUserData
	 && ((const ph7_expr_op *)pCur->pUserData)->iOp >= EXPR_OP_ASSIGN
	 && ((const ph7_expr_op *)pCur->pUserData)->iOp <= EXPR_OP_NULLC_ASSIGN
	 && ExprAssignAfterByRefSource(pGen,pCur) ){
		/* `$s = & $o = 1`: no operator writes to a reference assignment */
		rc = PH7_GenSyntaxError(pGen,pCur,ExprNoNodeTail(pGen,pCur,1));
		SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( !bAfterMemberOp && !iLastWasTerm && (pCur->nType & PH7_TK_OP) && pCur->pUserData
	 && (pCur->nType & PH7_TK_ID) == 0 ){
		/* A BINARY-only operator where an operand belongs (`$x = * 2;`, `[* 1]`):
		 * php's parser stops AT the operator and names it, with the closer the
		 * construct still wants -- not the `;` the expression runs into. A '&'
		 * opens a reference there, a ',' an omitted list element, a '+' or '-' is
		 * the sign this parser re-reads it as, a bare `yield` is an operand of its
		 * own (`yield * 1` is `(yield) * 1`), and after a `++`/`--` the operator
		 * may well be the postfix one's right side. */
		const ph7_expr_op *pBin = (const ph7_expr_op *)pCur->pUserData;
		if( pBin->iOp == EXPR_OP_REF
		 || (pBin->iOp == EXPR_OP_BAND && !ExprAmpOpensReference(&(*pGen),pCur) && !ExprInCallArguments(pGen,pCur)) ){
			/* `echo &$a`, `if (&$a)`, `for (;; &$a)`: no reference opens there --
			 * and a glued `=&` opens none anywhere (`f(=& $a)`, `[=& $a]`), its
			 * `=` being the token php names (after a stray `:` before it, which
			 * is php's error first: `$s : =& $o`) */
			if( pSeen && SySetUsed(pSeen) > 0 ){
				ph7_expr_node **apSeen = (ph7_expr_node **)SySetBasePtr(pSeen);
				sxi32 iColon = ExprStrayColonBefore(&(*pGen),apSeen,(sxi32)SySetUsed(pSeen));
				if( iColon >= 0 ){
					SyToken *pColon = apSeen[iColon]->pStart;
					rc = PH7_GenSyntaxError(pGen,pColon,ExprNoNodeTail(pGen,pColon,
						pColon > (SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprTokenEndsOperand(&pColon[-1])));
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			rc = PH7_GenSyntaxError(pGen,pCur,ExprStrayWordTail(pGen,pCur));
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( pBin->iPrec >= 5 && pBin->iOp != EXPR_OP_BAND && pBin->iOp != EXPR_OP_REF
		 && pBin->iOp != EXPR_OP_COMMA && pBin->iOp != EXPR_OP_ADD && pBin->iOp != EXPR_OP_SUB
		 && !ExprColonIsStray(&(*pGen),pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet) ? &pCur[-1] : 0)
		 && !( pGen->pTokenSet && pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		       && (pCur[-1].nType & (PH7_TK_KEYWORD|PH7_TK_ID))
		       && pCur[-1].sData.nByte == sizeof("yield")-1
		       && SyStrnicmp(pCur[-1].sData.zString,"yield",sizeof("yield")-1) == 0 )
		 && !( pGen->pTokenSet && pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		       && (pCur[-1].nType & PH7_TK_OP)
		       && pCur[-1].pUserData
		       && ( ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_INCR
		         || ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_DECR ) ) ){
			if( pSeen && SySetUsed(pSeen) > 0 ){
				/* (a stray `:` before it was php's error first: `$y : ( $c ? =`;
				 * so was a `( )` holding nothing: `( ( ) $c . .`) */
				ph7_expr_node **apSeen = (ph7_expr_node **)SySetBasePtr(pSeen);
				sxi32 iColon = ExprStrayColonBefore(&(*pGen),apSeen,(sxi32)SySetUsed(pSeen));
				sxi32 k;
				for( k = 0 ; iColon < 0 && k < (sxi32)SySetUsed(pSeen) ; ++k ){
					if( PH7_ExprEmptyGroupAt(pGen,apSeen[k]->pStart) ){
						rc = PH7_GenSyntaxError(pGen,&apSeen[k]->pStart[1],0);
						SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
				{
					/* (...so was a term refused before it: `$a = 1 -> $b = =`) */
					const char *zRefTail = 0;
					sxi32 nSeen = (sxi32)SySetUsed(pSeen);
					sxi32 iRef = ExprRefSourceRefusedBefore(&(*pGen),apSeen,nSeen,&zRefTail);
					if( iRef >= 0 && (iColon < 0 || iRef < iColon) ){
						SyToken *pAt = iRef < nSeen ? apSeen[iRef]->pStart : pCur;
						rc = PH7_GenSyntaxError(pGen,pAt,(zRefTail == 0 && GenStateTokIsArrowOrDc(pAt))
							? ExprNoNodeTail(pGen,pAt,1) : zRefTail);   /* (a number's member operator wants what follows an expression) */
						SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
				if( iColon >= 0 ){
					SyToken *pColon = apSeen[iColon]->pStart;
					rc = PH7_GenSyntaxError(pGen,pColon,ExprNoNodeTail(pGen,pColon,
						pColon > (SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprTokenEndsOperand(&pColon[-1])));
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			rc = PH7_GenSyntaxError(pGen,pCur,ExprStrayWordTail(pGen,pCur));
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( !bAfterMemberOp && !iLastWasTerm && pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && (pCur[-1].nType & PH7_TK_COLON) && PH7_ReservedWordKind(pCur) != PH7_RSV_NONE
	 && ExprSeenColonIsStray(pSeen,&pCur[-1]) ){
		/* a stray `:` before the word is php's error first (`f() : function {`),
		 * after a body read before it (`fn ( , $x ) ) : array`) */
		rc = SySetUsed(pSeen) > 0
			? PH7_ExprProbeBodiesBefore(&(*pGen),(ph7_expr_node **)SySetBasePtr(pSeen),(sxi32)SySetUsed(pSeen))
			: SXRET_OK;
		if( rc == SXRET_OK )
		rc = PH7_GenSyntaxError(pGen,&pCur[-1],ExprNoNodeTail(pGen,&pCur[-1],ExprTokenEndsOperand(&pCur[-2])));
		SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( !bAfterMemberOp && !iLastWasTerm ){
		rc = ExprReservedOperand(&(*pGen),pCur);
		if( rc != SXRET_OK ){
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc;
		}
	}
	/* Start collecting tokens */
	if( (pCur->nType & PH7_TK_ELLIPSIS)
	 && !(&pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_RPAREN)  /* the `(...)` forms: below */
	   && (pCur[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)))         /* (`f($a = ...)` is none) */
	 && (pCur[-1].nType & PH7_TK_COLON) == 0
	 && !ExprSpreadAllowed(&(*pGen),pCur) ){
		/* `echo ...$a`, `$x = ...$a`, `return ...$a`: a spread stands only where a
		 * call's argument or an array literal's entry opens -- php's parser names
		 * it anywhere else, after a comma eval()/empty() took none for first
		 * (`empty($a, ...$b)`) */
		SyToken *pBad = pCur,*pBack;
		sxi32 iBack = 0;
		for( pBack = &pCur[-1] ; pBack > (SyToken *)SySetBasePtr(pGen->pTokenSet) ; pBack-- ){
			if( pBack->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
				iBack++;
			}else if( (pBack->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) && iBack-- == 0 ){
				SyToken *pComma = (pBack->nType & PH7_TK_LPAREN) ? ExprConstructListRefused(pGen,&pBack[-1]) : 0;
				if( pComma && pComma < pCur ){
					pBad = pComma;
				}
				break;
			}
		}
		/* (a body read before it is php's to refuse first: `fn () : -> a => ] $x , ...`) */
		rc = (pSeen && SySetUsed(pSeen) > 0)
			? PH7_ExprProbeBodiesBefore(&(*pGen),(ph7_expr_node **)SySetBasePtr(pSeen),(sxi32)SySetUsed(pSeen))
			: SXRET_OK;
		if( rc == SXRET_OK )
		rc = PH7_GenSyntaxError(pGen,pBad,pBad == pCur ? ExprNoNodeTail(pGen,pCur,0) : 0);
		SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pCur->nType & PH7_TK_ELLIPSIS ){
		if( &pCur[1] < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,&pCur[1]) ){
			/* `f(... #[A] $a)`: the spread's operand is read with the `...`, so its
			 * group is looked at here */
			rc = ExprAttrTargetRefused(pGen,&pCur[1]);
			if( rc != SXRET_OK ){
				SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				return rc;
			}
		}
		if( &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pCur[1]) ){
			/* `f( ... :: 1 ] )`: a member operator opens no operand, and php's
			 * parser names it before its scanner meets the crossing closer */
			rc = PH7_GenSyntaxError(pGen,&pCur[1],0);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_OCB) ){
			/* `strlen ( ... { )`: no operand opens with a `{`, and php's parser
			 * names it before its scanner meets the closer crossing it */
			rc = PH7_GenSyntaxError(pGen,&pCur[1],0);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (pCur[-1].nType & PH7_TK_COLON)
		 && !( pCur - 2 > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		    && (pCur[-2].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
		    && (pCur[-3].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) )
		 && ExprColonIsStray(pGen,&pCur[-1]) ){
			/* `f( b : 2 : ...`: the colon is no label's, and php names it, wanting
			 * what the list wants after the argument before it */
			const char *zTail = ExprArgumentTail(pGen,&pCur[-1]);
			rc = PH7_GenSyntaxError(pGen,&pCur[-1],zTail ? zTail : ExprStrayCloser(pGen));
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (pCur[-1].nType & PH7_TK_COLON)
		 || ( &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_RPAREN) && (pCur[-1].nType & PH7_TK_LPAREN)
		   && !( pCur - 1 > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		      && (pCur[-2].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_SSTR|PH7_TK_DSTR))
		      && ((pCur[-2].nType & PH7_TK_OP) == 0 || (pCur[-2].nType & (PH7_TK_RPAREN|PH7_TK_CSB)))
		      && ( PH7_ReservedWordKind(&pCur[-2]) == PH7_RSV_NONE
		        || ExprWordIsMemberOrVariableName(pGen,&pCur[-2])
		        || ExprWordIsFunctionNow(&pCur[-2]) ) ) ) ){
			/* `f(a: ...)`: a named argument spreads nothing; `(...)` with no callee
			 * before it is no first-class callable -- php's parser names the `...`,
			 * or, right after a member operator (`$a->(...)`), the `(` standing
			 * where the member's name belongs */
			if( (pCur[-1].nType & PH7_TK_LPAREN) && pCur - 1 > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && (pCur[-2].nType & PH7_TK_COLON) && pSeen && ExprColonIsStray(pGen,&pCur[-2]) ){
				/* ...unless a stray `:` of this expression's own opened the group
				 * (`echo 1 : (...)`), which php's parser met first (a `case`'s colon
				 * stands before the expression) */
				ph7_expr_node **apSeenN = (ph7_expr_node **)SySetBasePtr(pSeen);
				sxu32 k;
				for( k = 0 ; k < SySetUsed(pSeen) ; ++k ){
					if( apSeenN[k] && apSeenN[k]->pStart == &pCur[-2] ){
						const char *zTail = ExprArgumentTail(pGen,&pCur[-2]);
						rc = PH7_GenSyntaxError(pGen,&pCur[-2],zTail ? zTail : ExprStrayCloser(pGen));
						SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
			}
			if( (pCur[-1].nType & PH7_TK_LPAREN) && pCur - 1 > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && (pCur[-2].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pCur[-2]) ){
				rc = PH7_GenSyntaxError(pGen,&pCur[-1],pCur[-2].sData.zString[0] == ':' ? 0
					: "identifier or variable or \"{\" or \"$\"");
			}else
			rc = PH7_GenSyntaxError(pGen,pCur,0);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (pCur[-1].nType & PH7_TK_COMMA) && pCur - 1 > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		 && (pCur[-2].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) ){
			/* `f( , ...)`: the argument before the comma is nothing, and php names
			 * that comma -- wanting the list's `)` after an earlier one */
			rc = PH7_GenSyntaxError(pGen,&pCur[-1],(pCur[-2].nType & PH7_TK_COMMA) ? "\")\"" : 0);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (pCur[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pCur[-1]) ){
			/* `f( A :: ... )`: a member's name belongs there, and php names the
			 * `...` standing in its place */
			rc = PH7_GenSyntaxError(pGen,pCur,pCur[-1].sData.zString[0] == ':' ? 0
				: "identifier or variable or \"{\" or \"$\"");
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_RPAREN)
		 && !(pCur[-1].nType & PH7_TK_LPAREN) ){
			/* `f(1, ...)`, `f(a: ...)`: only a lone `...` makes a first-class
			 * callable; after an argument it is an unpacking with no operand, and
			 * php's parser names the `)` */
			rc = PH7_GenSyntaxError(pGen,&pCur[1],0);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_RPAREN) ){
			/* First-class callable: `...` is the ENTIRE argument list — the next token is
			 * ')'. Consume only the '...' and return this node as a self-evaluating FCC
			 * marker (xCode set so ExprMakeTree accepts it as a lone terminal); the
			 * function-call code generator turns it into a Closure (OP_LOAD_FCC). */
			pNode->pEnd = pCur;
			pCur++;
			pNode->iFlags |= EXPR_NODE_FCC;
			pNode->xCode = PH7_CompileFccMarker;
			pGen->pIn = pCur;
			*ppNode = pNode;
			return SXRET_OK;
		}
		/* Argument unpacking: ...$expr — skip '...' and extract the expression.
		 * Mark the node so that the code generator emits PH7_OP_SPREAD after it. */
		if( &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_ELLIPSIS) ){
			/* `f(... ...)`: an unpacking wants an operand, and php's parser names the
			 * second `...` (the first-class callable form is a lone `...`) */
			rc = PH7_GenSyntaxError(pGen,&pCur[1],0);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		pCur++;
		pGen->pIn = pCur;
		SyMemBackendPoolFree(&pGen->pVm->sAllocator, pNode);
		rc = ExprExtractNode(pGen, ppNode, iLastWasTerm, 0/* a spread element is never a member name */);
		if( rc == SXRET_OK && *ppNode ){
			(*ppNode)->iFlags |= EXPR_NODE_SPREAD;
		}
		return rc;
	}
	if( (pCur->nType & PH7_TK_OSB) && !iLastWasTerm ){
		/* PHP 5.4 short array syntax: [1, 2, 3] or ['key' => 'value'].
		 * This '[' does not follow a term, so it is an array literal, not subscript.
		 */
		pCur++; /* Skip the opening '[' */
		PH7_DelimitNestedTokens(pCur,pGen->pEnd,PH7_TK_OSB,PH7_TK_CSB,&pCur);
		if( pCur < pGen->pEnd ){
			if( pNode->pStart != pGen->pArrayProbe && PH7_ExprSpanCrossesBrackets(pNode->pStart,pCur) ){
				/* `[ $a, { $b ]`: php's scanner refuses a crossed closer only once
				 * its parser has read every token before it, and that parser
				 * stops on the `{` no array entry opens with. Read the literal
				 * for its syntax first; the scanner's refusal is the answer only
				 * when nothing before it was refused. */
				SyToken *pSaveProbe = pGen->pArrayProbe;
				pGen->pArrayProbe = pNode->pStart;
				rc = PH7_GenProbeExprSyntax(pGen,pNode->pStart,&pCur[1],pGen->zClauseCloser);
				pGen->pArrayProbe = pSaveProbe;
				if( rc != SXRET_OK ){
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return rc;
				}
			}
			pCur++; /* Skip past the closing ']' */
		}else{
			rc = ExprUnterminatedList(pGen,pNode->pStart);
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			return rc;
		}
		/* Check if ']' is followed by '=' — if so, this is symmetric array
		 * destructuring (PHP 7.1 short list syntax), not an array literal.
		 */
		if( pCur < pGen->pEnd && (pCur->nType & PH7_TK_OP) ){
			ph7_expr_op *pOp = (ph7_expr_op *)pCur->pUserData;
			if( pOp && pOp->iVmOp == PH7_OP_STORE ){
				rc = ExprBareNestedList(&(*pGen),&pNode->pStart[1],&pCur[-1]);
				if( rc == SXRET_OK ){
					rc = ExprProbeListTargets(&(*pGen),&pNode->pStart[1],&pCur[-1],1);
				}
				if( rc != SXRET_OK ){
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				pNode->xCode = PH7_CompileShortList;
			}else{
				pNode->xCode = PH7_CompileShortArray;
			}
		}else{
			pNode->xCode = PH7_CompileShortArray;
		}
	}else if( !bAfterMemberOp && (pCur->nType & (PH7_TK_KEYWORD|PH7_TK_ID))
		&& &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_COLON)
		/* (a bare `exit` or `yield` after a `?` is its own operand: `$a ? exit : 2`) */
		&& !( (pCur->nType & PH7_TK_KEYWORD)
		   && ( SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_EXIT || SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_DIE
		     || SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_YIELD )
		   && pGen->pTokenSet && pCur > (SyToken *)SySetBasePtr(pGen->pTokenSet) && PH7_ExprTokenInStream(pGen,pCur) == pCur
		   && (pCur[-1].nType & PH7_TK_OP) && pCur[-1].pUserData
		   && ((const ph7_expr_op *)pCur[-1].pUserData)->iOp == EXPR_OP_QUESTY ) ){
		/* A RESERVED WORD immediately followed by a single ':' is a named-argument
		 * LABEL — php accepts all 73 of them there, since a parameter may be called
		 * anything (`function f($new, $print, $and)`). Sixteen of them were claimed
		 * by their own construct branch below instead, so `f(new: 1)`, `f(print: 2)`,
		 * `f(match: $m)` and thirteen more were a compile fatal on source php runs.
		 * The lexer gives `::` its own operator token, so the only other shape this
		 * can see — a bare word before a colon — is already a literal on the
		 * fallthrough path; a `?:` cannot reach here at all, its '?' being neither
		 * an identifier nor a keyword. The argument list is re-parsed from each
		 * argument's own first token, so there is no '(' to look back at and no way
		 * to scope this to call context; ExprProcessFuncArguments makes the
		 * POSITIONAL test that decides whether the label is really one. */
		pNode->pStart->nType &= ~PH7_TK_OP;
		ExprAssembleLiteral(&pCur,pGen->pEnd);
		pNode->xCode = PH7_CompileLiteral;
	}else if( bAfterMemberOp && (pCur->nType & PH7_TK_OP) && (pCur->nType & PH7_TK_ID) ){
		/* An alpha-stream operator-keyword (clone/new/and/or/xor/instanceof) used
		 * as a member NAME right after -> / ?-> / :: — e.g. $o->clone(), C::new(),
		 * $o->and() — is a plain identifier, exactly like the TK_KEYWORD member-name
		 * case below (PHP allows any keyword there). Clear PH7_TK_OP so ExprVerifyNodes
		 * / ExprMakeTree treat this as a term, not an operator with a NULL pOp. This
		 * must precede the clone(...) call-form branch so `$o->clone(...)` is a method
		 * call, not the clone() intrinsic. */
		pNode->pStart->nType &= ~PH7_TK_OP;
		ExprAssembleLiteral(&pCur,pGen->pEnd);
		pNode->xCode = PH7_CompileLiteral;
	}else if( (pCur->nType & PH7_TK_OP) && pCur->pUserData
		&& ((const ph7_expr_op *)pCur->pUserData)->iOp == EXPR_OP_CLONE
		&& &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_LPAREN)
		&& CloneCallFormFollows(pCur,pGen->pEnd) ){
		/* PHP 8.5 clone(...) call form: clone($object [, $withProperties]).
		 * `clone` is a real internal FUNCTION in php 8.5, so this spelling is an
		 * ordinary call — and every property the call machinery owns comes with
		 * it: named arguments, spread, the first-class-callable `clone(...)`, and
		 * the runtime ArgumentCountError/TypeError php raises for a degenerate
		 * argument list (PHL used to refuse `clone()` and a three-argument call at
		 * COMPILE time, and had no FCC form at all). `clone` is an alpha-stream
		 * operator token, so `clone(` is not auto-marked as a call the way `foo(`
		 * is: clear PH7_TK_OP and leave a plain name TERM behind, and the postfix
		 * pass then binds the '(' to it. The bare operator/statement form
		 * `clone $obj` (no immediately-following '(') keeps the precedence-1
		 * operator path below. */
		pNode->pStart->nType &= ~PH7_TK_OP;
		ExprAssembleLiteral(&pCur,pGen->pEnd);
		pNode->xCode = PH7_CompileLiteral;
	}else if( pCur->nType & PH7_TK_OP ){
		/* Point to the instance that describe this operator */
		pNode->pOp = (const ph7_expr_op *)pCur->pUserData;
		/* Advance the stream cursor */
		pCur++;
	}else if( pCur->nType & PH7_TK_DOLLAR ){
		/* Isolate variable */
		while( pCur < pGen->pEnd && (pCur->nType & PH7_TK_DOLLAR) ){
			pCur++; /* Variable variable */
			if( pCur < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
			 && PH7_GenAttrStrayAt(pGen,pCur,"variable or \"{\" or \"$\"",&rc) ){
				/* `$#[A] $a`: the group stands where the name was wanted */
				SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( pCur < pGen->pEnd ){
			if( (pCur->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && !PH7_TokenFollowsDollar(pCur) ){
				/* `$ x`: php's scanner makes a variable of a name only when it touches
				 * its `$`; apart, they are a lone '$' and a name its grammar has no
				 * place for. Right after an operand the lone `$` is the token php's
				 * parser refuses first (`$b $ x`). */
				SyToken *pDollar = pNode->pStart;
				if( iLastWasTerm ){   /* (an operand of this expression right before it) */
					rc = PH7_GenSyntaxError(pGen,pDollar,ExprNoNodeTail(pGen,pDollar,1));
					if( rc != SXERR_ABORT ){
						rc = SXERR_SYNTAX;
					}
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return rc;
				}
				rc = PH7_GenSyntaxError(pGen,pCur,"variable or \"{\" or \"$\"");
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				return rc;
			}else if (pCur->nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
				/* Variable name */
				pCur++;
			}else if( pCur->nType & PH7_TK_OCB /* '{' */ ){
				SyToken *pNameStart = &pCur[1];
				pCur++;
				/* Dynamic variable name,Collect until the next non nested '}' */
				PH7_DelimitNestedTokens(pCur,pGen->pEnd,PH7_TK_OCB, PH7_TK_CCB,&pCur);
				if( pCur < pGen->pEnd ){
					pCur++;
				}else{
					/* (the name is an expression, and a `;` inside it, outside any
					 * brace of its own, is where php's parser stops: `${ 1 ;`) */
					SyToken *pSemi;
					sxi32 nBrace = 0;
					for( pSemi = pNameStart ; pSemi < pGen->pEnd ; pSemi++ ){
						if( pSemi->nType & PH7_TK_OCB ){
							nBrace++;
						}else if( pSemi->nType & PH7_TK_CCB ){
							nBrace--;
						}else if( nBrace <= 0 && (pSemi->nType & PH7_TK_SEMI) ){
							break;
						}
					}
					if( pSemi < pGen->pEnd ){
						/* ...once what stands before it has read (`${ x = ;` is the `=`) */
						rc = pSemi > pNameStart ? PH7_GenProbeExprSyntax(&(*pGen),pNameStart,pSemi,0) : SXRET_OK;
						if( rc == SXRET_OK ){
							rc = PH7_GenSyntaxError(pGen,pSemi,0);
						}
						SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					/* Unterminated `${`. php names the token it ran out on (the ';'
					 * in `${unclosed;`), not the '$' the node started at -- pointing
					 * back at pNode->pStart reported a nameless variable "$". The
					 * delimiter search stops at the slice end, so the token php names
					 * usually sits just past it, still inside the chunk stream. */
					{
						SyToken *pBad = 0;
						if( pGen->pTokenSet ){
							SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
							SyToken *pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
							if( pCur >= pBase && pCur < pStreamEnd ){
								pBad = pCur;
							}
						}
						rc = PH7_GenSyntaxError(pGen,pBad,0);
					}
					if( rc != SXERR_ABORT ){
						rc = SXERR_SYNTAX;
					}
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return rc;
				}
			}else if( iLastWasTerm ){
				/* `$x $ = 1`: right after an operand the `$` is the second of two
				 * side by side, and php names it, not what failed to follow it */
				rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprNoNodeTail(pGen,pNode->pStart,1));
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				return rc;
			}else{
				/* A '$' followed by anything else is a php syntax error naming that
				 * token: `$(`, `$1`. This branch was MISSING, so the node silently
				 * covered only the '$' and the offending token drifted into a later
				 * node -- surfacing as an error at the wrong place entirely ("$("
				 * reported the ';', "$1" reported a modifiable-l-value complaint). */
				rc = PH7_GenSyntaxError(pGen,pCur,"variable or \"{\" or \"$\"");
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				return rc;
			}
		}
		pNode->xCode = PH7_CompileVariable;
		if( &pNode->pStart[1] < pCur && (pNode->pStart[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
			/* a plain `$name`: php's compiler gives it a CV slot right here */
			PH7_GenNoteCvName(pGen,&pNode->pStart[1]);
		}
	 }else if( !bAfterMemberOp && ( GenStateStartsReadonlyAnonClass(pCur,pGen->pEnd)
	        || ( GenStateIsReadonly(pCur) && ExprTokenFollowsNew(pGen,pCur)
	          && &pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_KEYWORD)
	          && SX_PTR_TO_INT(pCur[1].pUserData) == PH7_TKWRD_CLASS ) ) ){
		 /* `new readonly class(args) [extends/implements] { body }` (PHP 8.3).
		  * `readonly` is a context-sensitive ID, so it never reaches the keyword
		  * chain below and the `class` after it read as the `::class` constant --
		  * `syntax error, unexpected token "class"`. It is the ONLY modifier php
		  * allows here (ExprReservedOperand refuses the others at the `new`), and
		  * pest writes one in its parallel result printer. */
		 rc = ExprAssembleAnnonClass(&(*pGen),&pCur,pGen->pEnd);
		 if( rc != SXRET_OK ){
			 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			 return rc;
		 }
		 pNode->xCode = PH7_CompileAnnonClass;
	 }else if( pCur->nType & PH7_TK_KEYWORD ){
		 sxu32 nKeyword = (sxu32)SX_PTR_TO_INT(pCur->pUserData);
		 if( bAfterMemberOp ){
			 /* A keyword immediately after a member operator (->, ?->, ::) is a
			  * method/property NAME, not a language construct — PHP allows any
			  * keyword there (e.g. $g->throw(), $o->list(), $o->print()). Treat it
			  * as a plain literal like an ordinary identifier member name. Flag the
			  * token so GenStateLoadLiteral does not fold a reserved VALUE word
			  * (Enum::Null, C::Array, C::True) into its literal — the member name is
			  * the word itself. */
			 pCur->nType |= PH7_TK_MEMBER_NAME;
			 ExprAssembleLiteral(&pCur,pGen->pEnd);
			 pNode->xCode = PH7_CompileLiteral;
		 }else if( nKeyword == PH7_TKWRD_ARRAY ||  nKeyword == PH7_TKWRD_LIST ){
			 /* List/Array node */
			 if( &pCur[1] >= pGen->pEnd || (pCur[1].nType & PH7_TK_LPAREN) == 0 ){
				 /* Assume a literal */
				 ExprAssembleLiteral(&pCur,pGen->pEnd);
				 pNode->xCode = PH7_CompileLiteral;
			 }else{
				 SyToken *pListOpen = &pCur[1];
				 pCur += 2;
				 /* `list( { "k" => $d )`: an element php's parser refuses before a
				  * crossed closer its scanner would */
				 rc = PH7_GenProbeBeforeCrossedCloser(&(*pGen),pCur,pGen->pEnd,
					 PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS,"\")\"");
				 if( rc != SXRET_OK ){
					 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				 }
				 /* Collect array/list tokens */
				 PH7_DelimitNestedTokens(pCur,pGen->pEnd,PH7_TK_LPAREN /* '(' */, PH7_TK_RPAREN /* ')' */,&pCur);
				 if( pCur < pGen->pEnd ){
					 if( nKeyword == PH7_TKWRD_LIST ){
						 rc = ExprBareNestedList(&(*pGen),&pListOpen[1],pCur);
						 if( rc != SXRET_OK ){
							 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
							 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						 }
					 }
					 pCur++;
				 }else{
					 /* php names the token it stopped on, or the scanner's verdict */
					 rc = ExprUnterminatedList(pGen,pListOpen);
					 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					 return rc;
				 }
				 pNode->xCode = (nKeyword == PH7_TKWRD_LIST) ? PH7_CompileList : PH7_CompileArray;
				 if( pNode->xCode == PH7_CompileList ){
					 /* the list is read before what follows it (`list ( "k" => ) $d`) */
					 rc = ExprProbeListTargets(&(*pGen),&pListOpen[1],&pCur[-1],0);
					 if( rc != SXRET_OK ){
						 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
						 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					 }
				 }
				 if( pNode->xCode == PH7_CompileList ){
					 ph7_expr_op *pOp = (pCur < pGen->pEnd) ? (ph7_expr_op *)pCur->pUserData : 0;
					 if( pCur >= pGen->pEnd && GenStateListIsArrayElement(pGen,pListOpen) ){
						 /* `[list($a)]`, `["k" => list($a)]`: php's grammar takes a list()
						  * as an array element, and its compiler refuses one the array
						  * is no destructuring target for */
						 rc = PH7_GenCompileError(pGen,E_ERROR,pListOpen[-1].nLine,
							 "Cannot use list() as standalone expression");
						 if( rc != SXERR_ABORT && pGen->bFatalHeld ){
							 pGen->bFatalArmed = 1;
						 }
						 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
						 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					 }
					 if( pCur >= pGen->pEnd || (pCur->nType & PH7_TK_OP) == 0  || pOp == 0 || pOp->iVmOp != PH7_OP_STORE /*'='*/){
						 /* php names the token that stopped it (the ';' after `list($a,$b)`),
						  * not the `list` the construct started at. */
						 rc = PH7_GenSyntaxError(pGen,pCur < pGen->pEnd ? pCur : 0,"\"=\"");
						 if( rc != SXERR_ABORT ){
							 rc = SXERR_SYNTAX;
						 }
						 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
						 return rc;
					 }
				 }
			 }
		 }else if( nKeyword == PH7_TKWRD_YIELD ){
			 /* yield expression: collect tokens for the yielded value(s) */
			 pCur++; /* Skip 'yield' keyword */
			 if( pCur >= pGen->pEnd || ( !ExprTokenIsInfixOnly(pCur)
			   /* (a word that opens no operand leaves the yield bare: `return yield use`) */
			   && PH7_ReservedWordKind(pCur) != PH7_RSV_STRAY ) ){
				 ExprDelimitKeywordOperand(pCur,pGen->pEnd,&pCur,1);
			 }
			 pNode->xCode = PH7_CompileYield;
		 }else if( nKeyword == PH7_TKWRD_FUNCTION
			|| ( nKeyword == PH7_TKWRD_STATIC && &pCur[1] < pGen->pEnd
				 && (pCur[1].nType & PH7_TK_KEYWORD)
				 && SX_PTR_TO_INT(pCur[1].pUserData) == PH7_TKWRD_FUNCTION ) ){
			 /* Annonymous function: function (...) {...} or static function (...) {...} */
			  if( &pCur[1] >= pGen->pEnd ){
				 /* Assume a literal */
				ExprAssembleLiteral(&pCur,pGen->pEnd);
				pNode->xCode = PH7_CompileLiteral;
			 }else{
				 /* Assemble annonymous functions body */
				 rc = ExprAssembleAnnon(&(*pGen),&pCur,pGen->pEnd);
				 if( rc != SXRET_OK ){
					 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					 return rc;
				 }
				 pNode->xCode = PH7_CompileAnnonFunc;
			  }
		 }else if( nKeyword == PH7_TKWRD_CLASS
			 && ( ExprTokenFollowsNew(pGen,pCur)
			   || ( &pCur[1] < pGen->pEnd
			     && ( (pCur[1].nType & (PH7_TK_OCB/*'{'*/|PH7_TK_LPAREN/*'('*/))
				  || ( (pCur[1].nType & PH7_TK_KEYWORD)
					&& ( SX_PTR_TO_INT(pCur[1].pUserData) == PH7_TKWRD_EXTENDS
						|| SX_PTR_TO_INT(pCur[1].pUserData) == PH7_TKWRD_IMPLEMENTS ) ) ) ) ) ){
			 /* Anonymous class: new class(args) [extends/implements] { body }.
			  * Only when 'class' is followed by '{', '(', extends or implements —
			  * this excludes the '::class' constant (e.g. self::class), where
			  * 'class' is a plain name handled by the literal fallback below --
			  * or written right after `new`, where php's grammar has no other
			  * reading of the word and refuses a malformed header on its own
			  * terms (`new class 1 {}`, `new class;`). */
			 rc = ExprAssembleAnnonClass(&(*pGen),&pCur,pGen->pEnd);
			 if( rc != SXRET_OK ){
				 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				 return rc;
			 }
			 pNode->xCode = PH7_CompileAnnonClass;
		 }else if( (nKeyword == PH7_TKWRD_FN || nKeyword == PH7_TKWRD_STATIC)
			&& PH7_TokenOpensArrowFunc(pGen->pIn,pCur,pGen->pEnd) ){
			 /* PHP 7.4 arrow function: fn(...) => expr or static fn(...) => expr */
			 rc = ExprAssembleArrowFunc(&(*pGen),&pCur,pGen->pEnd);
			 if( rc != SXRET_OK ){
				 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				 return rc;
			 }
			 pNode->xCode = PH7_CompileArrowFunc;
		 }else if( nKeyword == PH7_TKWRD_MATCH ){
			 /* PHP 8.0 match expression: match(subject){ cond => result, ... } */
			 rc = ExprAssembleMatch(&(*pGen),&pCur,pGen->pEnd);
			 if( rc != SXRET_OK ){
				 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				 return rc;
			 }
			 pNode->xCode = PH7_CompileMatch;
		 }else if( nKeyword == PH7_TKWRD_THROW ){
			 /* PHP 8.0 throw expression: throw <expr>
			  * Consume the 'throw' keyword and all tokens up to the enclosing
			  * close delimiter; PH7_CompileThrowExpr will reparse the body. */
			 pCur++; /* Skip 'throw' */
			 ExprDelimitKeywordOperand(pCur,pGen->pEnd,&pCur,0);
			 pNode->xCode = PH7_CompileThrowExpr;
		 }else if( (nKeyword == PH7_TKWRD_EXIT || nKeyword == PH7_TKWRD_DIE)
			&& !(&pCur[1] < pGen->pEnd && (pCur[1].nType & PH7_TK_LPAREN)) ){
			 /* A bare `exit` (`$ok or die;`): php's exit() called with no
			  * argument, whatever operator follows it (`exit(` is the call's
			  * name, a literal) */
			 pCur++;
			 pNode->xCode = PH7_CompileBareExit;
		 }else if( PH7_IsLangConstruct(nKeyword,FALSE) == TRUE && &pCur[1] < pGen->pEnd ){
			 /* Language constructs [i.e: print,echo,die...] require special handling.
			  * Each of the six that reach here takes exactly ONE operand. */
			 ExprDelimitKeywordOperand(pCur,pGen->pEnd,&pCur,nKeyword == PH7_TKWRD_PRINT);
			 pNode->xCode = PH7_CompileLangConstruct;
		 }else{
			 /* Assume a literal */
			 if( nKeyword == PH7_TKWRD_DIE ){
				 /* `die(...)` is php's exit(): one token, T_EXIT, so the call its
				  * diagnostics and its first-class callable name is exit() -- the
				  * `die` function only answers to a call by NAME (`$f = 'die'`) */
				 SyStringInitFromBuf(&pCur->sData,"exit",sizeof("exit")-1);
			 }
			 ExprAssembleLiteral(&pCur,pGen->pEnd);
			 pNode->xCode = PH7_CompileLiteral;
		 }
	 }else if( pCur->nType & (PH7_TK_NSSEP|PH7_TK_ID) ){
		 /* Constants,function name,namespace path,class name... */
		 if( bAfterMemberOp ){
			 /* An identifier used as a member NAME right after -> / ?-> / :: is the
			  * name itself. null/true/false are lexed as PH7_TK_ID (not keywords), so
			  * `Enum::Null` / `C::True` would otherwise be folded to the literal VALUE
			  * by GenStateLoadLiteral, leaving an empty member name. Flag the token. */
			 pCur->nType |= PH7_TK_MEMBER_NAME;
		 }
		 ExprAssembleLiteral(&pCur,pGen->pEnd);
		 pNode->xCode = PH7_CompileLiteral;
		 if( pCur == &pNode->pStart[2] && (pNode->pStart->nType & PH7_TK_NSSEP) && pGen->nParseOnly == 0
		  && ( ( pCur < pGen->pEnd && (pCur->nType & PH7_TK_OP) && pCur->sData.nByte == 2
		      && SyMemcmp(pCur->sData.zString,"::",2) == 0
		      && !( &pCur[1] < pGen->pEnd && pCur[1].sData.nByte == sizeof("class")-1
		         && SyStrnicmp(pCur[1].sData.zString,"class",sizeof("class")-1) == 0 ) )
		    || ( pNode->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet) && (pNode->pStart[-1].nType & PH7_TK_OP)
		      && pNode->pStart[-1].pUserData
		      && ( ((const ph7_expr_op *)pNode->pStart[-1].pUserData)->iOp == EXPR_OP_NEW
		        || ((const ph7_expr_op *)pNode->pStart[-1].pUserData)->iOp == EXPR_OP_INSTOF ) ) )
		  && PH7_GenFqScopeWordRefused(pGen,pNode->pStart,pGen->pEnd,&rc) ){
			 /* a class reference: `new \self`, `$a instanceof \parent`, `\static::X` */
			 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
			 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		 }
	 }else{
		 if( (pCur->nType & (PH7_TK_LPAREN|PH7_TK_RPAREN|PH7_TK_COMMA|PH7_TK_COLON|PH7_TK_CSB|PH7_TK_OCB|PH7_TK_CCB)) == 0 ){
			 /* Point to the code generator routine */
			 pNode->xCode = PH7_GetNodeHandler(pCur->nType);
			 if( pNode->xCode == 0 && (pCur->nType & PH7_TK_SEMI) && pGen->pTokenSet ){
				 /* `A :: { ( ) ;`: an empty group earlier in the statement, which no
				  * call owns, is php's error first -- at its `)` */
				 SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
				 SyToken *pFrom = pCur,*p;
				 while( pFrom > pBase && (pFrom[-1].nType & PH7_TK_SEMI) == 0 ){
					 pFrom--;
				 }
				 for( p = pFrom ; p + 1 < pCur ; p++ ){
					 if( (p->nType & PH7_TK_LPAREN) && (p[1].nType & PH7_TK_RPAREN)
					  && (p == pFrom || ( !ExprTokenEndsOperand(&p[-1])   /* (no callee: `fn()`, `array()`) */
					      && (p[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 )) ){
						 rc = PH7_GenSyntaxError(pGen,&p[1],0);
						 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
						 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					 }
				 }
				 {
					 /* `$o -> { : 1 ;`: a braced name the `;` ran into unclosed is an
					  * expression of its own, and its own error comes first */
					 SyToken *pOpen = 0;
					 sxi32 nDepth = 0;
					 for( p = &pCur[-1] ; p >= pFrom ; p-- ){
						 if( p->nType & PH7_TK_CCB ){
							 nDepth++;
						 }else if( p->nType & PH7_TK_OCB ){
							 if( nDepth == 0 ){
								 pOpen = p;
								 break;
							 }
							 nDepth--;
						 }
					 }
					 if( pOpen && pOpen > pBase && &pOpen[1] < pCur && pGen->nParseOnly == 0
					  && ( (pOpen[-1].nType & PH7_TK_DOLLAR)
					    || ((pOpen[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pOpen[-1])) ) ){
						 rc = PH7_GenProbeExprSyntax(pGen,&pOpen[1],pCur,0);
						 if( rc != SXRET_OK ){
							 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
							 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						 }
					 }
				 }
			 }
			 if( pNode->xCode == 0 ){
				 rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprNoNodeTail(pGen,pNode->pStart,iLastWasTerm));
				 if( rc != SXERR_ABORT ){
					 rc = SXERR_SYNTAX;
				 }
				 SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
				 return rc;
			 }
		 }
		/* Advance the stream cursor */
		pCur++;
	 }
	/* Point to the end of the token stream */
	pNode->pEnd = pCur;
	/* Save the node for later processing */
	*ppNode = pNode;
	/* Synchronize cursors */
	pGen->pIn = pCur;
	return SXRET_OK;
}
/*
 * Point to the next expression that should be evaluated shortly.
 * The cursor stops when it hit a comma ',' or a semi-colon and the nesting
 * level is zero.
 */
PH7_PRIVATE sxi32 PH7_GetNextExpr(SyToken *pStart,SyToken *pEnd,SyToken **ppNext)
{
	SyToken *pCur = pStart;
	sxi32 iNest = 0;
	if( pCur >= pEnd || (pCur->nType & PH7_TK_SEMI/*';'*/) ){
		/* Last expression */
		return SXERR_EOF;
	}
	while( pCur < pEnd ){
		if( (pCur->nType & (PH7_TK_COMMA/*','*/|PH7_TK_SEMI/*';'*/)) && iNest <= 0){
			break;
		}
		if( pCur->nType & (PH7_TK_LPAREN/*'('*/|PH7_TK_OSB/*'['*/|PH7_TK_OCB/*'{'*/) ){
			iNest++;
		}else if( pCur->nType & (PH7_TK_RPAREN/*')'*/|PH7_TK_CSB/*']'*/|PH7_TK_CCB/*'}*/) ){
			iNest--;
		}
		pCur++;
	}
	*ppNext = pCur;
	return SXRET_OK;
}
/*
 * Release one node -- its own storage and the argument set it carries, and
 * nothing else. The tree it is part of is NOT walked: every node an expression
 * ever produced is in the extraction set, and that set is what owns them (see
 * PH7_ExprFreeTree).
 */
static void ExprFreeNode(ph7_gen_state *pGen,ph7_expr_node *pNode)
{
	SySetRelease(&pNode->aNodeArgs);
	SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
}
/*
 * Free every node of an expression.
 *
 * The EXTRACTION SET owns the nodes, one entry per node, in the order the
 * tokens were read -- which is the only container that ever sees all of them.
 * Tree building runs on a COPY of that list and consumes it by NULLING each
 * slot it folds in, so a walk from the roots reaches only what ended up in a
 * tree: every delimiter a fold swallowed ('(' ')' '[' ']' ',' and the label
 * and colon of a named argument) was dropped from the copy and then reachable
 * from nothing. That leaked 17% of all the nodes an ordinary program compiles
 * -- 40,072 of 235,466 on one 40-file lint run, 5.1 MB held for the life of
 * the process -- because the compiler's AST is pool-allocated and the pool is
 * only handed back at VM teardown, so no leak checker ever named it.
 *
 * Freeing from the set instead of from the roots also makes the count exact in
 * the other direction: a node cannot be reached twice, so the ownership rule
 * that used to have to be maintained at every fold site ("null it here, free
 * it there, and never both") is gone.
 */
PH7_PRIVATE sxi32 PH7_ExprFreeTree(ph7_gen_state *pGen,SySet *pNodeSet)
{
	ph7_expr_node **apNode;
	sxu32 n;
	apNode = (ph7_expr_node **)SySetBasePtr(pNodeSet);
	for( n = 0  ; n < SySetUsed(pNodeSet) ; ++n ){
		if( apNode[n] ){
			ExprFreeNode(&(*pGen),apNode[n]);
		}
	}
	SySetReset(pNodeSet);
	return SXRET_OK;
}
/*
 * Return TRUE if any node in the expression subtree is the nullsafe
 * operator `?->`.  Used by write-context checks to reject assignments,
 * references, and unset() that target any link of a nullsafe chain
 * (PHP 8.0 makes this a compile fatal:
 * "Can't use nullsafe operator in write context").
 */
/*
 * TRUE when this node's operator is a link of an ACCESS CHAIN -- `->`, `?->`,
 * `::`, `[`, a call -- or one of the prefix unaries php hoists an assignment out
 * of, so that `!$a?->b = 1` is `!($a?->b = 1)` and the `!` still stands over the
 * target. Everything else (a comparison, `&&`, `+`) is a NEIGHBOUR of the target,
 * not part of it.
 */
static int ExprIsAccessChainRoot(ph7_expr_node *pNode)
{
	if( pNode == 0 || pNode->pOp == 0 ){
		return 0;
	}
	if( pNode->pOp->iOp == EXPR_OP_ARROW || pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
	 || pNode->pOp->iOp == EXPR_OP_DC || pNode->pOp->iOp == EXPR_OP_SUBSCRIPT
	 || pNode->pOp->iOp == EXPR_OP_FUNC_CALL ){
		return 1;
	}
	return (pNode->iFlags & EXPR_NODE_PARENS) == 0
		&& (pNode->pOp->iPrec == 4 /* -, +, !, ~, @, (cast) */
		 || pNode->pOp->iOp == EXPR_OP_CLONE);
}
/*
 * TRUE when the ACCESS CHAIN this node roots contains a `?->`. Unlike
 * PH7_ExprContainsNullsafe it stops at the first link that is not one, so a
 * nullsafe standing in a NEIGHBOURING operand -- `$o?->m() !== null && $x = 1`,
 * where php's target is `$x` alone -- is not mistaken for one in the target.
 */
static int ExprChainHasNullsafe(ph7_expr_node *pNode)
{
	while( ExprIsAccessChainRoot(pNode) ){
		if( pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW ){
			return 1;
		}
		pNode = pNode->pLeft;
	}
	return 0;
}
PH7_PRIVATE int PH7_ExprChainHasNullsafe(ph7_expr_node *pNode)
{
	return ExprChainHasNullsafe(pNode);
}
PH7_PRIVATE int PH7_ExprContainsNullsafe(ph7_expr_node *pNode)
{
	if( pNode == 0 ){
		return 0;
	}
	if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW ){
		return 1;
	}
	if( PH7_ExprContainsNullsafe(pNode->pLeft) ){
		return 1;
	}
	if( pNode->pOp && (pNode->pOp->iOp == EXPR_OP_ARROW || pNode->pOp->iOp == EXPR_OP_DC) ){
		/* The right of `->`/`::` is the member's NAME: a `?->` inside a braced one
		 * (`$o->{$n?->p} = 1`) is read for the name, and not a link of the chain
		 * being written. */
		return 0;
	}
	if( PH7_ExprContainsNullsafe(pNode->pRight) ){
		return 1;
	}
	return 0;
}
/*
 * TRUE when a `::` node names a class CONSTANT (`A::K`, `A::class`) rather than
 * a static PROPERTY (`A::$s`, `A::$$name`).
 *
 * php's grammar puts the two in different rules and only the property is a
 * `variable`: a class constant is a `constant`, which nothing but a DEREFERENCE
 * (`A::K[0]`, `A::K->p`) can turn into one — and that dereference answers a
 * TEMPORARY. So `A::K = 5`, `A::K++` and `unset(A::K)` are php PARSE errors
 * while `A::K[0] = 5` is its "Cannot use temporary expression in write
 * context". PHL treated every `::` as class-level STORAGE, so the first three
 * were reported at runtime with a PH7-ism (or, for `A::K++` and `--A::K`, ran in
 * silence) and the fourth wrote into a discarded copy of the constant.
 *
 * The token after `::` decides it: a static property always spells a `$`.
 */
PH7_PRIVATE int PH7_ExprNodeIsClassConst(ph7_expr_node *pNode)
{
	if( pNode == 0 || pNode->pOp == 0 || pNode->pOp->iOp != EXPR_OP_DC ){
		return FALSE;
	}
	if( pNode->pRight == 0 || pNode->pRight->pStart == 0 ){
		/* Not linked yet / nothing to look at: keep the old permissive answer. */
		return FALSE;
	}
	if( (pNode->pRight->pStart[-1].nType & PH7_TK_OCB)
	 && (pNode->pRight->pStart[-2].nType & PH7_TK_OP) && pNode->pRight->pStart[-2].pUserData
	 && ((const ph7_expr_op *)pNode->pRight->pStart[-2].pUserData)->iOp == EXPR_OP_DC ){
		/* `C::{$p}`: php 8.3's dynamic CONSTANT fetch, whatever the braces hold --
		 * the operand starts inside them */
		return TRUE;
	}
	return (pNode->pRight->pStart->nType & PH7_TK_DOLLAR) == 0;
}
/*
 * Check if the given node is a modifialbe l/r-value.
 * Return TRUE if modifiable.FALSE otherwise.
 *
 * This is the SHAPE question only: is the target an access chain at all?
 * Whether the chain's BASE may be written through is php's separate rule, made
 * at codegen by GenStateWriteTargetCheck (php: zend_compile_var_inner) so every
 * write kind — `=`, `+=`, `=&`, `++`, `unset()`, a foreach target — reaches it
 * and reports php's own two refusals instead of a message naming the operator.
 */
PH7_PRIVATE int PH7_ExprIsModifiableValue(ph7_expr_node *pNode)
{
	sxi32 iExprOp;
	if( pNode->iFlags & EXPR_NODE_PARENS ){
		/* php's `'(' expr ')'` is only the BASE of a variable (`($a)[0]`,
		 * `($o)->p`), never one itself: `($a) = 1`, `++($a)`, `$r =& ($a)` and
		 * `unset(($a))` are all parse errors there. */
		return FALSE;
	}
	if( pNode->pOp == 0 ){
		return pNode->xCode == PH7_CompileVariable ? TRUE : FALSE;
	}
	iExprOp = pNode->pOp->iOp;
	if( iExprOp == EXPR_OP_ARROW /*'->' */ ){
			return TRUE;
	}
	if( iExprOp == EXPR_OP_DC /*'::'*/ ){
		/* `C::$s` is storage; `C::K` is a constant, and php's grammar will not
		 * take one as a write target at all. */
		return PH7_ExprNodeIsClassConst(pNode) ? FALSE : TRUE;
	}
	if( iExprOp == EXPR_OP_SUBSCRIPT/*'[]'*/ ){
		/* A subscript is a writable shape whatever it subscripts. php compiles
		 * and RUNS `f()[0] = 5` and `str_split("ab")[0] = "z"` — the write lands
		 * on the temporary the call answered and is discarded — and refuses a
		 * literal/cast/computed/`new` base with a wording of its own. Screening
		 * the base here rejected both alike with `'=': Left operand must be a
		 * modifiable l-value`, and did it BEFORE the codegen check that knows
		 * php's rules could speak. */
		return TRUE;
	}
	if( iExprOp == EXPR_OP_FUNC_CALL ){
		/* A call is a shape both ways: as a reference SOURCE (`$r =& f()`) it is
		 * php-legal, and as a write TARGET it is php's own compile fatal naming
		 * the kind of call, which GenStateWriteTargetCheck raises. */
		return TRUE;
	}
	/* Not a modifiable l or r-value */
	return FALSE;
}
/*
 * The ", expecting" tail php prints for a token that cannot continue the
 * expression it stopped in: the closer the enclosing construct set (`;` after
 * `return`, `,`/`;` after `echo`, `)` for an argument list or a for() post
 * clause, `]` for a subscript …); a for() clause defaults to `;` when nothing
 * more specific was set. php prints no clause for a plain expression
 * statement, so a NULL closer stays clauseless.
 */
static const char * ExprStrayCloser(ph7_gen_state *pGen)
{
	if( pGen->zClauseCloser == 0 && pGen->nCommaExprOk > 0 ){
		return "\";\"";
	}
	return pGen->zClauseCloser;
}
/*
 * php refuses a write to something that is not a `variable` in its GRAMMAR, so
 * what comes out is a SYNTAX error naming a token — never a sentence about the
 * operator, which is all PHL had ("'=': Left operand must be a modifiable
 * l-value", "'++' operator needs l-value", and two more for `=&` and `unset()`).
 * Which token php names depends on which side of the operator the offending
 * operand sits, and both shapes are here:
 *
 *   the operand LEFT of the operator (`5 = 1`, `A::K += 1`, `(1+2)++`) —  php
 *   has already shifted it and stops AT the operator, so that is what it names.
 */
/*
 * Does a postfix step's operand still sit inside a PREFIX one (`--A--`,
 * `++A::B--`, `--[1]++`)? php's parser read the prefix `--` wanting a variable,
 * and a name, a class constant, a magic constant or a short array can still
 * become one -- so the postfix token it stops on is named with what would have
 * gone on: `->`, `?->` or `[`. (A string or a parenthesized operand reaches
 * the same clause on another path; a number is refused at itself.)
 */
static int ExprPrefixStepWantsMember(ph7_gen_state *pGen,const ph7_expr_node *pOperand)
{
	const ph7_expr_node *pFirst = pOperand;
	const SyToken *pBefore;
	sxi32 iOp;
	if( pOperand == 0 || (pOperand->iFlags & EXPR_NODE_PARENS) || pGen->pTokenSet == 0 ){
		return 0;
	}
	while( pFirst->pOp && pFirst->pLeft ){
		pFirst = pFirst->pLeft;   /* an operator node starts at its operator: `A::B` at `::` */
	}
	if( pFirst->pStart == 0 || pFirst->pStart <= (SyToken *)SySetBasePtr(pGen->pTokenSet) ){
		return 0;
	}
	pBefore = &pFirst->pStart[-1];
	if( (pBefore->nType & PH7_TK_OP) == 0 || pBefore->pUserData == 0 ){
		return 0;
	}
	iOp = ((const ph7_expr_op *)pBefore->pUserData)->iOp;
	if( iOp != EXPR_OP_INCR && iOp != EXPR_OP_DECR ){
		return 0;
	}
	if( pOperand->pOp == 0 ){
		return pOperand->xCode == PH7_CompileShortArray
			|| (pOperand->xCode == PH7_CompileLiteral && (pOperand->pStart->nType & PH7_TK_ID));
	}
	return pOperand->pOp->iOp == EXPR_OP_DC && pOperand->pRight && pOperand->pRight->pOp == 0
		&& pOperand->pRight->xCode != PH7_CompileVariable;
}
static sxi32 ExprWriteTargetNotAVariable(ph7_gen_state *pGen,ph7_expr_node *pOpNode)
{
	sxi32 rc;
	if( pOpNode->pOp && pOpNode->pOp->iOp == EXPR_OP_REF ){
		/* php lexes `=&` as `=` then `&`, and stops on the `=`. */
		const char *zExpect = ExprStrayCloser(pGen);
		rc = PH7_GenCompileError(pGen,E_PARSE,
			pOpNode->pStart ? pOpNode->pStart->nLine : 0,
			zExpect ? "syntax error, unexpected token \"=\", expecting %s"
			        : "syntax error, unexpected token \"=\"",zExpect);
	}else{
		rc = PH7_GenSyntaxError(pGen,pOpNode->pStart,ExprStrayCloser(pGen));
	}
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * A token pointer one PAST the last token of a subtree is only a real token
 * while the subtree is not the last thing in the file. `<?php --A::K` (no
 * terminator) walked off the end of the stream and named a garbage token on
 * line 0; php says "unexpected end of file" there, which is what
 * PH7_GenSyntaxError answers for a NULL. Returns pTok, or 0 when it is outside
 * the chunk's token stream.
 */
PH7_PRIVATE SyToken * PH7_ExprTokenInStream(ph7_gen_state *pGen,SyToken *pTok)
{
	SyToken *pBase, *pStreamEnd;
	if( pTok == 0 || pGen->pTokenSet == 0 ){
		return pTok;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
	return (pTok >= pBase && pTok < pStreamEnd) ? pTok : 0;
}
/*
 * A binary operator with nothing after it in its slice: php stops on the token
 * past the operator -- a group's `)`, an argument's `)`, a then-branch's `:` --
 * where it wanted the right operand, not on the end of the whole statement.
 */
static sxi32 ExprRightOperandMissing(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iOp,ph7_expr_node *pOp)
{
	/* (a body before the operator -- a match's, a closure's -- is read first:
	 * `match(1) { 1 , 2 ; } >` is the `;` in it) */
	sxi32 rc = PH7_ExprProbeBodiesBefore(&(*pGen),apNode,iOp);
	if( rc != SXRET_OK ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,pOp->pEnd),0);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * Whether pNode has the shape of php's `variable` (or a destructuring list), the
 * only left side its grammar takes before an assignment operator: a variable, a
 * subscript, a member, a call, a static property. A literal, a constant (a class
 * one too), a match, a closure, `new`, an operator's result or anything in
 * parentheses is not -- php's parser stops on the `=` after one.
 */
static int ExprNodeHasVariableShape(const ph7_expr_node *pNode)
{
	if( pNode == 0 || (pNode->iFlags & EXPR_NODE_PARENS) ){
		return 0;
	}
	if( pNode->pOp == 0 ){
		return pNode->xCode == PH7_CompileVariable || pNode->xCode == PH7_CompileShortArray
			|| pNode->xCode == PH7_CompileArray || pNode->xCode == PH7_CompileList
			|| pNode->xCode == PH7_CompileShortList;
	}
	switch( pNode->pOp->iOp ){
	case EXPR_OP_FUNC_CALL:
		/* ...not a construct's own call, `isset($a)`, `empty($a)`, `eval("")` */
		return !( pNode->pLeft && pNode->pLeft->pOp == 0
		       && PH7_ReservedWordKind(pNode->pLeft->pStart) == PH7_RSV_PAREN
		       && !(pNode->pLeft->pStart->sData.nByte == sizeof("readonly")-1
		         && SyStrnicmp(pNode->pLeft->pStart->sData.zString,"readonly",sizeof("readonly")-1) == 0) );
	case EXPR_OP_SUBSCRIPT: case EXPR_OP_ARROW: case EXPR_OP_NULLSAFE_ARROW:
		return 1;
	case EXPR_OP_DC:
		/* `A::$p`, not `A::B` */
		return pNode->pRight && pNode->pRight->pOp == 0 && pNode->pRight->xCode == PH7_CompileVariable;
	case EXPR_OP_LOGNOT: case EXPR_OP_BITNOT: case EXPR_OP_UMINUS: case EXPR_OP_UPLUS:
	case EXPR_OP_TYPECAST: case EXPR_OP_ALT: case EXPR_OP_CLONE:
		/* a prefix operator takes a whole expression to php: `!$a = 1` is
		 * `!($a = 1)`, so its operand is what the `=` follows */
		return ExprNodeHasVariableShape(pNode->pLeft ? pNode->pLeft : pNode->pRight);
	default:
		return 0;
	}
}
/*
 *   the operand RIGHT of the operator (`--A::K`, `$r =& "s"`, `unset(GK)`) — it
 *   was shifted as a `constant`/`dereferencable_scalar`, so php runs past it and
 *   stops on whatever FOLLOWS, still expecting the dereference that would have
 *   made it a variable. A bare integer/float is the exception: nothing in php's
 *   grammar dereferences one, so the literal itself is named.
 */
/*
 * The token php's parser stops on when a write target opens with a construct
 * its `variable` never starts with -- `print`, `fn`/`function`, `include`,
 * `throw`, `yield`, `match`, `isset(`, `exit`, a backtick, a heredoc: that
 * first token, before anything the construct would read. `static` opens a
 * variable only as `static::`, so before a closure the word after it is
 * named, wanting the `::` (*pzTail). Answers 0 when pTarget could open one.
 */
PH7_PRIVATE SyToken * PH7_ExprTargetOpensNoVariable(ph7_expr_node *pTarget,const char **pzTail)
{
	SyToken *pMin = 0,*pMax = 0;
	*pzTail = 0;
	PH7_ExprSubtreeSpan(pTarget,&pMin,&pMax);
	if( pMin == 0 ){
		return 0;
	}
	return PH7_ExprTokenOpensNoVariable(pMin,pMax,pzTail);
}
/* The same question of the token pMin, the target running up to pMax. */
PH7_PRIVATE SyToken * PH7_ExprTokenOpensNoVariable(SyToken *pMin,SyToken *pMax,const char **pzTail)
{
	*pzTail = 0;
	if( pMin->nType & (PH7_TK_BSTR|PH7_TK_HEREDOC|PH7_TK_NOWDOC) ){
		return pMin;
	}
	switch( PH7_ReservedWordKind(pMin) ){
	case PH7_RSV_FUNC: case PH7_RSV_PREFIX: case PH7_RSV_OPERAND:
		return pMin;
	case PH7_RSV_PAREN:
		/* `array(...)` is a dereferencable scalar, `readonly(` a call */
		if( (pMin->sData.nByte == sizeof("array")-1 && SyStrnicmp(pMin->sData.zString,"array",sizeof("array")-1) == 0)
		 || (pMin->sData.nByte == sizeof("readonly")-1 && SyStrnicmp(pMin->sData.zString,"readonly",sizeof("readonly")-1) == 0) ){
			return 0;
		}
		return pMin;
	case PH7_RSV_STATIC:
		if( pMax && &pMin[1] < pMax && PH7_ReservedWordKind(&pMin[1]) == PH7_RSV_FUNC ){
			*pzTail = "\"::\"";
			return &pMin[1];
		}
		return 0;
	default:
		return 0;
	}
}
PH7_PRIVATE sxi32 PH7_ExprOperandNotAVariable(ph7_gen_state *pGen,ph7_expr_node *pOperand)
{
	SyToken *pOpener;
	const char *zOpenerTail;
	SyToken *pMin = 0, *pMax = 0;
	sxi32 rc;
	if( pOperand && pOperand->pOp == 0 && (pOperand->iFlags & EXPR_NODE_PARENS) == 0
	 && pOperand->xCode == PH7_CompileShortArray && pOperand->pEnd > &pOperand->pStart[1]
	 && (pOperand->pEnd[-1].nType & PH7_TK_CSB) ){
		/* An array literal's elements are read before the dereference it
		 * lacks is wanted: `& [ $a 0 ]` is the `0` */
		rc = PH7_GenProbeListElements(pGen,&pOperand->pStart[1],&pOperand->pEnd[-1],
			PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW,"\"]\"");
		if( rc == SXRET_OK && (pOperand->pEnd[-2].nType & PH7_TK_ARRAY_OP) ){
			rc = PH7_GenSyntaxError(pGen,&pOperand->pEnd[-1],0);   /* (`[ 1 => ]`: the value owed) */
		}
		if( rc != SXRET_OK ){
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	pOpener = PH7_ExprTargetOpensNoVariable(pOperand,&zOpenerTail);
	if( pOpener ){
		/* `--print 1`, `unset(isset($a))`: no variable opens with it */
		rc = PH7_GenSyntaxError(pGen,pOpener,zOpenerTail);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	/* php reads the operand from its FIRST token, so it stops past the LEADING
	 * chain, not past the whole operand: `($a) + 1` names the `+`, `$a = 1`
	 * the `=`, `($a) ? 1 : 2` the `?`, and a prefix operator (`-$a`,
	 * `(int)$a`) is named itself, being no start of a variable at all. Descend
	 * the leftmost operand of every operator that is no dereference; a
	 * parenthesised group or a dereference chain is the chain php read. */
	while( pOperand && pOperand->pOp && (pOperand->iFlags & EXPR_NODE_PARENS) == 0 ){
		ph7_expr_node *apChild[3];
		ph7_expr_node *pFirst = 0;
		SyToken *pFirstTok = 0;
		sxi32 iOp = pOperand->pOp->iOp;
		sxu32 i;
		if( iOp == EXPR_OP_NEW ){
			/* `unset(new A())`: php 8.4 reads `new A()` as the head of a
			 * dereference, and names what stands where the dereference is wanted
			 * -- or, with no argument list, where its `(` is */
			SyToken *pNMin = 0,*pNMax = 0;
			PH7_ExprSubtreeSpan(pOperand,&pNMin,&pNMax);
			if( pNMax ){
				int bArgs = (pNMax[-1].nType & (PH7_TK_RPAREN|PH7_TK_CCB)) != 0;   /* (an anonymous class's body ends it too) */
				rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,pNMax),
					bArgs ? "\"->\" or \"?->\" or \"[\"" : "\"(\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( iOp == EXPR_OP_ARROW || iOp == EXPR_OP_NULLSAFE_ARROW || iOp == EXPR_OP_DC
		 || iOp == EXPR_OP_SUBSCRIPT || iOp == EXPR_OP_FUNC_CALL ){
			break;
		}
		apChild[0] = pOperand->pLeft;
		apChild[1] = pOperand->pRight;
		apChild[2] = pOperand->pCond;
		for( i = 0 ; i < SX_ARRAYSIZE(apChild) ; ++i ){
			SyToken *pCMin = 0, *pCMax = 0;
			if( apChild[i] == 0 ){
				continue;
			}
			PH7_ExprSubtreeSpan(apChild[i],&pCMin,&pCMax);
			if( pCMin && (pFirstTok == 0 || pCMin < pFirstTok) ){
				pFirstTok = pCMin;
				pFirst = apChild[i];
			}
		}
		if( pFirst == 0 || pOperand->pStart < pFirstTok ){
			rc = PH7_GenSyntaxError(pGen,pOperand->pStart,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		pOperand = pFirst;
	}
	if( pOperand && pOperand->pOp == 0 && pOperand->pStart
	 && (pOperand->iFlags & EXPR_NODE_PARENS) == 0
	 && (pOperand->pStart->nType & (PH7_TK_INTEGER|PH7_TK_REAL)) ){
		rc = PH7_GenSyntaxError(pGen,pOperand->pStart,0);
	}else{
		/* The whole SUBTREE has to be stepped over, not just the node's own
		 * tokens: `A::K` and `(1+2)` each named an inner token otherwise. The
		 * span's max is already one past the last token. */
		PH7_ExprSubtreeSpan(pOperand,&pMin,&pMax);
		if( pMax && pOperand && pOperand->pOp && pOperand->pOp->iOp == EXPR_OP_DC
		 && pOperand->pRight && pOperand->pRight->pStart
		 && (pOperand->pRight->pStart[-1].nType & PH7_TK_OCB) && (pMax->nType & PH7_TK_CCB) ){
			pMax++;   /* `C::{"A"}`: the fetch's own `}` is part of it */
		}
		rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,pMax),
			"\"->\" or \"?->\" or \"[\"");
	}
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * A linked binary operator node tighter than `=&`'s pass (precedence 5..11:
 * `**` to the equality operators) that the user did not parenthesise.
 */
static int ExprIsUngroupedBinary(const ph7_expr_node *pNode)
{
	return pNode && pNode->pOp && pNode->pLeft && pNode->pRight
		&& (pNode->iFlags & EXPR_NODE_PARENS) == 0
		&& pNode->pOp->iPrec >= 5 && pNode->pOp->iPrec <= 11;
}
/*
 * Whether the brackets over [pOpen,pClose] -- pClose the closer DELIMITED to
 * pair with pOpen, by its own kind alone -- cross somewhere (`[ { ]`): a
 * closer that does not match the innermost bracket open before it. Deeper
 * than the stack kept, they are taken to pair.
 */
PH7_PRIVATE int PH7_ExprSpanCrossesBrackets(const SyToken *pOpen,const SyToken *pClose)
{
	sxu32 aOpen[64];
	sxi32 nOpen = 0;
	const SyToken *p;
	for( p = pOpen ; p <= pClose ; p++ ){
		sxu32 nType = p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB);
		if( nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( nOpen >= (sxi32)SX_ARRAYSIZE(aOpen) ){
				return 0;
			}
			aOpen[nOpen++] = nType;
		}else if( nType ){
			sxu32 nWant = (nType & PH7_TK_RPAREN) ? PH7_TK_LPAREN : ((nType & PH7_TK_CSB) ? PH7_TK_OSB : PH7_TK_OCB);
			if( nOpen == 0 || aOpen[nOpen-1] != nWant ){
				return 1;
			}
			nOpen--;
		}
	}
	return 0;
}
/* Forward declaration */
static sxi32 ExprMakeTree(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 nToken);
static const char * ExprStrayWordTail(ph7_gen_state *pGen,const SyToken *pTok);
/* How many nodes of tree-building scratch PH7_ExprMakeTree carries in its own
 * frame. One pointer each, and an expression longer than this borrows from the
 * pool instead -- 64 covers everything a hand-written statement is likely to
 * be, and the frame only exists while ONE expression is being folded (a nested
 * one is compiled later, from the tree). */
#define EXPR_STACK_NODES 64
/* Macro to check if the given node is a terminal.
 * A node is a term if it has no operator, or has already been linked into an
 * expression tree (pLeft set for binary ops, or pCond+pRight for a fully
 * linked ternary/elvis node). */
#define NODE_ISTERM(NODE) (apNode[NODE] && (!apNode[NODE]->pOp || apNode[NODE]->pLeft || (apNode[NODE]->pCond && apNode[NODE]->pRight) ))
/*
 * Is the node after apNode[iTerm] an unlinked `++`/`--` -- a postfix step that php
 * applies to the term before an outer `clone` takes it (`clone $i++`)?
 */
static int ExprPostfixStepFollows(ph7_expr_node **apNode,sxi32 nToken,sxi32 iTerm)
{
	sxi32 iNext = iTerm + 1;
	while( iNext < nToken && apNode[iNext] == 0 ){
		iNext++;
	}
	return iNext < nToken && apNode[iNext]->pOp && apNode[iNext]->pOp->iPrec == 3
		&& apNode[iNext]->pLeft == 0
		&& (apNode[iTerm]->iFlags & EXPR_NODE_PARENS) == 0;
}
static SyToken * ExprSubtreeFirstToken(ph7_expr_node *pNode);
/*
 * Two operands side by side in apNode[0..iTo) -- `$i++ $j` -- that a refusal
 * further right (a dangling `,` or `--`) must not overtake: php reads left to
 * right and names the second one. SXRET_OK when there are none.
 */
static sxi32 ExprAdjacentTermsBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iTo)
{
	sxi32 j, iTerm = -1;
	sxi32 rc;
	for( j = 0 ; j < iTo ; ++j ){
		if( apNode[j] == 0 ){
			continue;
		}
		if( iTerm >= 0 && NODE_ISTERM(j) ){
			SyToken *pBadTok = ExprSubtreeFirstToken(apNode[j]);
			rc = PH7_GenSyntaxError(pGen,pBadTok ? pBadTok : apNode[j]->pStart,ExprStrayCloser(pGen));
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		iTerm = NODE_ISTERM(j) ? j : -1;
	}
	return SXRET_OK;
}
/*
 * Buid an expression tree for each given function argument.
 * When errors,PH7 take care of generating the appropriate error message.
 */
/*
 * The first token over apNode[iFrom..iTo) that no single expression takes at
 * its own level: a `:` no `?` before it opened (`f(1: 2)`, `(a: 1)`) and, with
 * bComma, a comma (`($a, $b)`). Answers its slot, or -1. Brackets nest; a
 * folded subtree or a short array literal is one term.
 */
static sxi32 ExprFirstStrayMark(ph7_expr_node **apNode,sxi32 iFrom,sxi32 iTo,int bComma)
{
	sxi32 j, iInner = 0, nQuesty = 0;
	for( j = iFrom ; j < iTo ; ++j ){
		const ph7_expr_node *pNode = apNode[j];
		if( pNode == 0 || pNode->pLeft || pNode->pRight || pNode->pCond ){
			continue;
		}
		if( (pNode->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB))
		 && pNode->xCode != PH7_CompileShortArray && pNode->xCode != PH7_CompileShortList ){
			iInner++;
		}else if( pNode->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iInner--;
		}else if( iInner == 0 ){
			if( bComma && (pNode->pStart->nType & PH7_TK_COMMA) ){
				return j;
			}
			if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_QUESTY ){
				nQuesty++;
			}else if( pNode->pStart->nType & PH7_TK_COLON ){
				if( nQuesty == 0 ){
					return j;
				}
				nQuesty--;
			}
		}
	}
	return -1;
}
/*
 * Is the `list(` whose `(` is pOpen a whole array element -- right after an
 * array literal's `[`, an `array(`, a `,` or a key's `=>`, with the element
 * ending at the slice's end on the literal's `,`, `]` or `)`?
 */
static int GenStateListIsArrayElement(ph7_gen_state *pGen,SyToken *pOpen)
{
	SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	SyToken *pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
	const SyToken *pBefore;
	if( pOpen - 2 < pBase || pGen->pEnd >= pStreamEnd
	 || (pGen->pEnd->nType & (PH7_TK_COMMA|PH7_TK_CSB|PH7_TK_RPAREN)) == 0 ){
		return 0;
	}
	pBefore = &pOpen[-2];
	if( pBefore->nType & (PH7_TK_OSB|PH7_TK_COMMA|PH7_TK_ARRAY_OP) ){
		return 1;
	}
	return (pBefore->nType & PH7_TK_LPAREN) && pBefore > pBase && (pBefore[-1].nType & PH7_TK_KEYWORD)
		&& SX_PTR_TO_INT(pBefore[-1].pUserData) == PH7_TKWRD_ARRAY;
}
static sxi32 ExprProcessFuncArguments(ph7_gen_state *pGen,ph7_expr_node *pOp,ph7_expr_node **apNode,sxi32 nToken)
{
	sxi32 iNest,iCur,iNode;
	sxi32 rc;
	/* php: a stray token in a call argument is `... expecting ")"`. Each arg's
	 * tree is built by the shared ExprMakeTree below, whose leftover-node error
	 * reads this. Saved/restored so a nested call or array element inside an arg
	 * gets its own closer. */
	const char *zSaveArg = pGen->zClauseCloser;
	pGen->zClauseCloser = "\")\"";
	/* Process function arguments from left to right */
	iCur = 0;
	for(;;){
		if( iCur >= nToken ){
			/* No more arguments to process */
			break;
		}
		iNode = iCur;
		iNest = 0;
		while( iCur < nToken ){
			if( apNode[iCur] ){
				if( (apNode[iCur]->pStart->nType & PH7_TK_COMMA) && apNode[iCur]->pLeft == 0 && iNest <= 0 ){
					break;
				}else if( (apNode[iCur]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB))
					&& apNode[iCur]->pLeft == 0
					&& apNode[iCur]->xCode != PH7_CompileShortArray
					&& apNode[iCur]->xCode != PH7_CompileShortList ){
					/* A short-array/short-list literal ([...]) is extracted as a single
					 * self-contained node that already consumed its matching ']', so its
					 * opening '[' has no separate closing node to balance iNest. Treat it
					 * as a term, not an opening bracket, otherwise iNest stays >0 and the
					 * following comma is never seen as an argument separator (collapsing
					 * e.g. array_merge([1],[2]) to just [2]). The same holds for any
					 * already-folded subtree (pLeft != 0): a nested call collapsed inside
					 * a parenthesised group -- (f())->m() -- keeps the LPAREN bit on its
					 * root while its ')' was nulled, so counting it would strand iNest > 0
					 * and swallow the following argument separator. */
					iNest++;
				}else if( (apNode[iCur]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CCB|PH7_TK_CSB))
					&& apNode[iCur]->pLeft == 0 ){
					iNest--;
				}
			}
			iCur++;
		}
		if( iCur > iNode ){
			SyString sArgName = {0, 0};
			/* Check for named argument pattern: identifier ':' expr.
			 * PHP allows reserved keywords as parameter names (e.g. function
			 * f($class){}), so accept PH7_TK_KEYWORD labels here too. */
			if( (iCur - iNode) >= 2
				&& apNode[iNode]
				&& (apNode[iNode]->pStart->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
				&& apNode[iNode]->xCode == PH7_CompileLiteral
				&& apNode[iNode+1]
				&& (apNode[iNode+1]->pStart->nType & PH7_TK_COLON) ){
				SyToken *pLabel = apNode[iNode]->pStart;
				if( pGen->pTokenSet && pLabel > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				 && PH7_ExprTokenInStream(pGen,pLabel) == pLabel && (pLabel[-1].nType & PH7_TK_ELLIPSIS) ){
					/* `f(... b : 2)`: a spread's operand is no label -- the `b` is a
					 * constant and its `:` is php's error, wanting the list's `)` */
					rc = PH7_GenSyntaxError(&(*pGen),apNode[iNode+1]->pStart,"\")\"");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				/* Named argument detected: save the name and drop the label and
				 * colon nodes from the working copy. Dropping is all a fold ever
				 * does now -- the extraction set frees them (PH7_ExprFreeTree). */
				SyToken *pColon = apNode[iNode+1]->pStart;
				sArgName = apNode[iNode]->pStart->sData;
				apNode[iNode] = 0;
				apNode[iNode+1] = 0;
				iNode += 2;
				/* Guard: the value expression must not be empty (`f(a:)`,
				 * `f(a:, b: 1)`): php's parser names the token after the colon. */
				if( iNode >= iCur ){
					rc = PH7_GenSyntaxError(&(*pGen),&pColon[1],0);
					if( rc != SXERR_ABORT ){
						rc = SXERR_SYNTAX;
					}
					pGen->zClauseCloser = zSaveArg;
					return rc;
				}
			}
			{
				/* `f(1: 2)`, `f(a: b: 1)`: a `:` is a named argument's only right
				 * after its label. php's parser reads what stands before it, then
				 * names it -- wanting the list's `)` once an argument was read. */
				sxi32 iMark = ExprFirstStrayMark(apNode,iNode,iCur,0);
				if( iMark >= 0 ){
					SyToken *pMark = apNode[iMark]->pStart;
					const char *zTail = "\")\"";
					rc = SXRET_OK;
					if( iMark > iNode ){
						rc = ExprMakeTree(&(*pGen),&apNode[iNode],iMark - iNode);
					}else{
						zTail = sArgName.nByte > 0 ? 0 : ExprStrayWordTail(&(*pGen),pMark);
					}
					if( rc == SXRET_OK ){
						rc = PH7_GenSyntaxError(&(*pGen),pMark,zTail);
					}
					pGen->zClauseCloser = zSaveArg;
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			if( apNode[iNode] && (apNode[iNode]->pStart->nType & PH7_TK_AMPER /*'&'*/) ){
				/* `f(&$a)`: call-time pass-by-reference left php's grammar in 5.4 --
				 * its parser names the `&`, wanting the list's `)` after a comma. */
				rc = PH7_GenSyntaxError(&(*pGen),apNode[iNode]->pStart,
					ExprArgumentTail(&(*pGen),apNode[iNode]->pStart));
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				pGen->zClauseCloser = zSaveArg;
				return rc;
			}
			{
				/* `...$expr` flags the argument's FIRST node at extraction
				 * time; when the expression is more than a lone terminal
				 * (a call, member access, ...) tree-building roots the span
				 * at a DIFFERENT node — carry the spread mark onto the root
				 * or the code generator never emits OP_SPREAD (f(...mk())
				 * used to pass the whole array as one argument). Scan for
				 * the first LIVE node: an outer paren pass may already have
				 * collapsed a leading group — `...(new S)->pair()` — leaving
				 * NULL slots ahead of the flagged subtree. */
				int bSpreadArg = 0;
				sxi32 iScan;
				for( iScan = iNode ; iScan < iCur ; iScan++ ){
					if( apNode[iScan] ){
						bSpreadArg = (apNode[iScan]->iFlags & EXPR_NODE_SPREAD) != 0;
						break;
					}
				}
				ExprMakeTree(&(*pGen),&apNode[iNode],iCur-iNode);
				if( bSpreadArg && apNode[iNode] ){
					apNode[iNode]->iFlags |= EXPR_NODE_SPREAD;
				}
			}
			if( apNode[iNode] ){
				if( sArgName.nByte > 0 ){
					apNode[iNode]->iFlags |= EXPR_NODE_NAMED_ARG;
					apNode[iNode]->sArgName = sArgName;
				}
				/* Put a pointer to the root of the tree in the arguments set */
				SySetPut(&pOp->aNodeArgs,(const void *)&apNode[iNode]);
			}else{
				/* No expression before comma: php names the comma, with the
				 * closer a list that takes a trailing comma wanted there. */
				if( iCur < nToken && apNode[iCur] ){
					rc = PH7_GenSyntaxError(&(*pGen),apNode[iCur]->pStart,
						ExprStrayWordTail(&(*pGen),apNode[iCur]->pStart));
				}else{
					rc = PH7_GenCompileError(&(*pGen),E_PARSE,pOp->pStart->nLine,
						"syntax error, unexpected token \",\"");
				}
				if( rc != SXERR_ABORT ){
					rc = SXERR_SYNTAX;
				}
				pGen->zClauseCloser = zSaveArg;
				return rc;
			}
		}else{
			/* Comma with no preceding argument */
			rc = PH7_GenSyntaxError(&(*pGen),apNode[iCur]->pStart,
				ExprStrayWordTail(&(*pGen),apNode[iCur]->pStart));
			if( rc != SXERR_ABORT ){
				rc = SXERR_SYNTAX;
			}
			pGen->zClauseCloser = zSaveArg;
			return rc;
		}
		/* Jump trailing comma */
		if( iCur < nToken && apNode[iCur] && (apNode[iCur]->pStart->nType & PH7_TK_COMMA) ){
			iCur++;
			if( iCur >= nToken ){
				/* Trailing comma after last argument */
				break;
			}
		}
	}
	pGen->zClauseCloser = zSaveArg;
	return SXRET_OK;
}
 /*
  * The FIRST source token of a (sub)tree. A linked subtree keeps its OPERATOR
  * node at the array slot (`$i < 3` lives at the `<` slot, `@@$b` at the first
  * `@`), so apNode[i]->pStart names an interior token for an infix op. php names
  * the start of the stray expression — the leftmost SOURCE token. Tokens live in
  * one contiguous set, so that is simply the minimum pStart pointer across the
  * whole subtree; a prefix operator (`@`) is its own leftmost token, an infix one
  * (`<`) is not, and this covers both without assuming which child a node uses.
  */
 static SyToken * ExprSubtreeFirstToken(ph7_expr_node *pNode)
 {
	 SyToken *pMin;
	 SyToken *pChild;
	 if( pNode == 0 ){
		 return 0;
	 }
	 pMin = pNode->pStart;
	 pChild = ExprSubtreeFirstToken(pNode->pLeft);
	 if( pChild && (pMin == 0 || pChild < pMin) ){
		 pMin = pChild;
	 }
	 pChild = ExprSubtreeFirstToken(pNode->pRight);
	 if( pChild && (pMin == 0 || pChild < pMin) ){
		 pMin = pChild;
	 }
	 return pMin;
 }
 /*
  * The token just PAST a (sub)tree: the largest exclusive end across it, so the
  * token php's parser stops on when the expression is complete but the grammar
  * wanted more (a ternary's `:`, its else expression).
  */
 static SyToken * ExprSubtreePastToken(ph7_expr_node *pNode)
 {
	 /* the subtree's whole extent: a call's arguments and its `)` included,
	  * which a walk of pLeft/pRight/pCond alone stopped short of (`$a ? f(1) ;`
	  * named the 1) */
	 SyToken *pMin = 0,*pMax = 0;
	 PH7_ExprSubtreeSpan(pNode,&pMin,&pMax);
	 return pMax;
 }
/*
 * TRUE when php's grammar cannot apply the postfix operator iOp ('(' call,
 * '[', '->', '?->', '::') to the bare term pNode. A NUMBER, a heredoc and a
 * nowdoc are a `scalar` but not a `dereferencable_scalar`, so nothing follows
 * them. A magic constant is a `constant`: subscripting it and reaching through
 * it with `->` are runtime questions, but it is no `name`, so it is neither a
 * function to call nor a class before `::`. Each is php's parse error naming
 * the operator. Here a call on a number was a grouping paren that vanished
 * (`echo 1();` printed 1), a heredoc was subscripted, and the rest were
 * refused at RUN time or with a sentence of our own. A parenthesised group is
 * php's `'(' expr ')'`, which dereferences anything.
 */
static int ExprNotDereferencable(const ph7_expr_node *pNode,sxi32 iOp)
{
	static const char * const azMagic[] = {
		"__LINE__", "__FILE__", "__DIR__", "__FUNCTION__", "__CLASS__",
		"__METHOD__", "__NAMESPACE__", "__TRAIT__", "__PROPERTY__"
	};
	const SyString *pName;
	sxu32 i;
	if( pNode == 0 || pNode->pOp || (pNode->iFlags & EXPR_NODE_PARENS) ){
		return FALSE;
	}
	if( pNode->xCode == PH7_CompileNumLiteral || pNode->xCode == PH7_CompileHereDoc
	 || pNode->xCode == PH7_CompileNowDoc
	 /* A closure LITERAL is no `dereferencable` either, which is why every IIFE
	  * in the wild is written `(function () {…})()`; nor is a match, an `expr`
	  * of its own in php's grammar (`match (1) { … }[0]`). */
	 || pNode->xCode == PH7_CompileAnnonFunc || pNode->xCode == PH7_CompileArrowFunc
	 || pNode->xCode == PH7_CompileMatch
	 /* nor a bare `exit` (`exit[0]`) */
	 || pNode->xCode == PH7_CompileBareExit ){
		return TRUE;
	}
	if( (iOp != EXPR_OP_FUNC_CALL && iOp != EXPR_OP_DC)
	 || pNode->xCode != PH7_CompileLiteral || pNode->pEnd != &pNode->pStart[1]
	 || (pNode->pStart->nType & PH7_TK_MEMBER_NAME) ){
		return FALSE;
	}
	pName = &pNode->pStart->sData;
	for( i = 0 ; i < SX_ARRAYSIZE(azMagic) ; ++i ){
		if( pName->nByte == SyStrlen(azMagic[i])
		 && SyStrnicmp(pName->zString,azMagic[i],pName->nByte) == 0 ){
			return TRUE;
		}
	}
	return FALSE;
}
/*
 * php's `new` takes a class_name_reference -- a name, `static`, a `( expr )`
 * group, or a new_variable (`$c`, then `[…]`, `->p`, `::$s`) -- and only the
 * new_variable may be dereferenced before the constructor arguments. TRUE when
 * the term at iLeft is the operand of a still-unlinked `new` and is no
 * variable: `new ($c)->x`, `new C->x`, `new static[0]` are parse errors at
 * the operator, where here the dereference bound inside the operand and
 * `new` was applied to what it answered.
 */
static int ExprNewOperandNotDereferencable(ph7_expr_node **apNode,sxi32 iLeft)
{
	ph7_expr_node *pTerm = apNode[iLeft];
	sxi32 iNew = iLeft - 1;
	while( iNew >= 0 && apNode[iNew] == 0 ){
		iNew--;
	}
	if( iNew < 0 || apNode[iNew]->pOp == 0 || apNode[iNew]->pOp->iOp != EXPR_OP_NEW
	 || apNode[iNew]->pLeft ){
		return FALSE;
	}
	if( pTerm->iFlags & EXPR_NODE_PARENS ){
		return TRUE;
	}
	return pTerm->pOp == 0 && pTerm->xCode != PH7_CompileVariable
		&& pTerm->xCode != PH7_CompileAnnonClass;
}
/*
 * Refuse the postfix operator pOp on a term ExprNotDereferencable() answered
 * for: php's parse error names the operator.
 */
static sxi32 ExprRefuseDereference(ph7_gen_state *pGen,ph7_expr_node *pOp)
{
	sxi32 rc = PH7_GenSyntaxError(pGen,pOp->pStart,ExprStrayCloser(pGen));
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * The full RAW token extent of a linked subtree: minimum pStart / maximum pEnd
 * over every node (pLeft/pRight/pCond and postfix aNodeArgs children), widened
 * by one token on each side for a node whose group parens were consumed by
 * ExprMakeTree's paren pass (EXPR_NODE_PARENS — its '('/')' slots were nulled,
 * but token contiguity guarantees they sit exactly one token outside the inner
 * extent). Tokens live in one contiguous set, so pointer min/max IS source
 * order. Consumed by the assert() source-text capture, which
 * needs the argument's whole source span where a root's own pStart/pEnd name
 * only the operator token. Note: nested redundant groups `((x))` share the
 * single PARENS bit, so only one paren layer is recovered — the renderer
 * strips redundant outermost parens anyway, matching php's export.
 */
PH7_PRIVATE void PH7_ExprSubtreeSpan(ph7_expr_node *pNode,SyToken **ppMin,SyToken **ppMax)
{
	SyToken *pMin;
	SyToken *pMax;
	SyToken *pCMin = 0;
	SyToken *pCMax = 0;
	ph7_expr_node **apArg;
	sxu32 n;
	if( pNode == 0 ){
		return;
	}
	pMin = pNode->pStart;
	pMax = pNode->pEnd;
	if( (pNode->iFlags & EXPR_NODE_FCC) && pMax ){
		/* A first-class callable's marker ends AT its `...` (the call's
		 * argument list is that one token), where every other terminal ends
		 * one token past itself. */
		pMax++;
	}
	PH7_ExprSubtreeSpan(pNode->pLeft,&pCMin,&pCMax);
	PH7_ExprSubtreeSpan(pNode->pRight,&pCMin,&pCMax);
	PH7_ExprSubtreeSpan(pNode->pCond,&pCMin,&pCMax);
	apArg = (ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs);
	for( n = 0 ; n < SySetUsed(&pNode->aNodeArgs) ; ++n ){
		PH7_ExprSubtreeSpan(apArg[n],&pCMin,&pCMax);
	}
	if( pCMin && (pMin == 0 || pCMin < pMin) ){
		pMin = pCMin;
	}
	if( pCMax && (pMax == 0 || pCMax > pMax) ){
		pMax = pCMax;
	}
	if( (pNode->iFlags & EXPR_NODE_PARENS) && pMin && pMax ){
		sxi32 nGroup = 1 + ((pNode->iFlags & EXPR_NODE_PAREN_EXTRA) >> EXPR_NODE_PAREN_SHIFT);
		pMin -= nGroup;
		pMax += nGroup;
	}
	if( pNode->pOp && pMax
	 && (pNode->pOp->iOp == EXPR_OP_FUNC_CALL || pNode->pOp->iOp == EXPR_OP_SUBSCRIPT) ){
		/* A postfix call/subscript's extent stops AT its closing ')' / ']' (the
		 * closer's node was consumed building the postfix op); token contiguity
		 * puts the closer exactly at the extent, so widen one token past it. */
		pMax++;
		if( (pMax[-1].nType & PH7_TK_COMMA) && (pMax->nType & PH7_TK_RPAREN) ){
			/* ...a trailing comma (`f(1, )`) stands between the last argument
			 * and the closer: the extent stopped at the comma */
			pMax++;
		}
	}
	if( pMin && (*ppMin == 0 || pMin < *ppMin) ){
		*ppMin = pMin;
	}
	if( pMax && (*ppMax == 0 || pMax > *ppMax) ){
		*ppMax = pMax;
	}
}
/*
 * The first of two OPERANDS side by side among apNode[0..nToken) at the top
 * level (a bracketed group is judged when its own level is built, a closed one is
 * an operand of its own), or -1. *pbInQuesty: it stands inside a ternary's
 * middle, where php names no closer.
 */
/*
 * A match's arms, a closure's, an arrow function's or an anonymous class's
 * body, or an array literal's entries, among apNode[0..iUpTo) is read by php's
 * parser before anything after it:
 * built here only when compiled, each is judged for its grammar alone first
 * (`match ($x) { 1, } 2`, `fn () {} : 1`). SXRET_OK when none of them spoke.
 */
/*
 * A paren closed among apNode[0..iUpTo) -- a group, or a call's arguments -- is
 * read by php's parser whole, before anything after it: each is read for its
 * syntax alone first (`( $c ? : ) ?? $e $d` is the group's `)`, `f( 1 + ) 2`
 * the argument's). SXRET_OK when none of them spoke.
 */
static sxi32 ExprProbeParensBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iUpTo)
{
	sxi32 j,k,iDepth,rc;
	for( j = 0 ; j < iUpTo ; ++j ){
		const ph7_expr_node *pBy;
		if( apNode[j] == 0 || apNode[j]->pEnd != &apNode[j]->pStart[1]
		 || (apNode[j]->pStart->nType & PH7_TK_LPAREN) == 0 ){
			continue;
		}
		pBy = j > 0 ? apNode[j-1] : 0;
		for( iDepth = 0, k = j + 1 ; k < iUpTo ; ++k ){
			if( apNode[k] && apNode[k]->pEnd == &apNode[k]->pStart[1] ){
				if( apNode[k]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					iDepth++;
				}else if( apNode[k]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					if( iDepth-- == 0 ){
						break;
					}
				}
			}
		}
		if( k >= iUpTo ){
			continue;   /* not closed before: the level is still open (a paren inside it may be) */
		}
		if( &apNode[j]->pStart[1] < apNode[k]->pStart ){
			if( pBy && ( (pBy->pOp == 0 && pBy->xCode)
			   || (pBy->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ) ){
				/* a call's arguments, each an expression of its own past a
				 * named argument's label; `f(...)` is none */
				SyToken *pA,*pPiece = &apNode[j]->pStart[1];
				SyToken *pClose = apNode[k]->pStart;
				sxi32 nLvl = 0;
				rc = SXRET_OK;
				for( pA = pPiece ; pA <= pClose && rc == SXRET_OK ; pA++ ){
					if( pA < pClose && (pA->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) ){
						nLvl++;
					}else if( pA < pClose && (pA->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ){
						nLvl--;
					}else if( pA == pClose || (nLvl == 0 && (pA->nType & PH7_TK_COMMA)) ){
						if( &pPiece[1] < pA && (pPiece->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
						 && (pPiece[1].nType & PH7_TK_COLON) ){
							pPiece += 2;   /* `a: 1` */
							if( pPiece == pA ){
								/* `g ( c : )`: the label's value is missing, and php
								 * names what stands in its place */
								rc = PH7_GenSyntaxError(&(*pGen),pA,0);
								rc = rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
								break;
							}
						}
						if( pPiece < pA && !(&pPiece[1] == pA && (pPiece->nType & PH7_TK_ELLIPSIS)) ){
							rc = PH7_GenProbeExprSyntax(&(*pGen),pPiece,pA,"\")\"");
						}
						pPiece = &pA[1];
					}
				}
			}else{
				rc = PH7_GenProbeExprSyntax(&(*pGen),&apNode[j]->pStart[1],apNode[k]->pStart,0);
			}
			if( rc != SXRET_OK ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		j = k;
	}
	return SXRET_OK;
}
/*
 * What the level apNode stands at wants after a whole operand: the clause's
 * own closer at the top, or the bracket's -- a call's `)`, a subscript's `]`
 * (a group's names none).
 */
static const char * ExprLevelCloser(ph7_gen_state *pGen,const SyToken * const *apOpen,sxi32 iDepth,sxi32 nKept)
{
	const SyToken *pOpen;
	if( iDepth == 0 ){
		return pGen->zClauseCloser;
	}
	if( iDepth > nKept ){
		return 0;
	}
	pOpen = apOpen[iDepth-1];
	if( pOpen->nType & PH7_TK_OSB ){
		return "\"]\"";
	}
	if( (pOpen->nType & PH7_TK_LPAREN) && pOpen > (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && ExprTokenEndsOperand(&pOpen[-1]) ){
		return "\")\"";
	}
	return 0;
}
PH7_PRIVATE sxi32 PH7_ExprProbeBodiesBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iUpTo)
{
	sxi32 j,rc;
	const SyToken *apOpen[32];   /* brackets open before apNode[j] */
	sxi32 iDepth = 0;
	for( j = 0 ; j < iUpTo ; ++j ){
		if( apNode[j] && apNode[j]->pEnd == &apNode[j]->pStart[1] ){
			if( apNode[j]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
				if( iDepth < (sxi32)SX_ARRAYSIZE(apOpen) ){
					apOpen[iDepth] = apNode[j]->pStart;
				}
				iDepth++;
			}else if( (apNode[j]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) && iDepth > 0 ){
				iDepth--;
			}
		}
		if( apNode[j] && apNode[j]->pOp == 0
		 && ( apNode[j]->xCode == PH7_CompileMatch || apNode[j]->xCode == PH7_CompileAnnonFunc
		   || apNode[j]->xCode == PH7_CompileAnnonClass || apNode[j]->xCode == PH7_CompileArrowFunc
		   || apNode[j]->xCode == PH7_CompileShortArray || apNode[j]->xCode == PH7_CompileArray )
		 /* (one a stray closer cut short is the scanner's crossing to name:
		  * `match ($y) { 1 ) , 2 => 3 }`) */
		 && !(apNode[j]->xCode != PH7_CompileAnnonClass && apNode[j]->pEnd > apNode[j]->pStart
		      && PH7_ExprSpanCrossesBrackets(apNode[j]->pStart,&apNode[j]->pEnd[-1])) ){
			/* (an arrow function's body runs to the clause's end at the
			 * expression's own level: `echo fn() => a $n )` wants the echo's
			 * "," or ";", or the call's or the subscript's it stands in) */
			const char *zCloser = 0;
			if( apNode[j]->xCode == PH7_CompileArrowFunc ){
				zCloser = ExprLevelCloser(pGen,apOpen,iDepth,(sxi32)SX_ARRAYSIZE(apOpen));
			}
			rc = PH7_GenProbeExprSyntax(&(*pGen),apNode[j]->pStart,apNode[j]->pEnd,zCloser);
			if( rc != SXRET_OK ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( apNode[j] && apNode[j]->pOp == 0 && apNode[j]->xCode == PH7_CompileYield
		 && &apNode[j]->pStart[2] < apNode[j]->pEnd && ExprYieldFromAt(pGen,&apNode[j]->pStart[1]) ){
			/* a `yield from` operand is one expression, no `key =>` pair
			 * (`yield from gen => )`, `yield from gen $k )`) */
			rc = PH7_GenProbeExprSyntax(&(*pGen),&apNode[j]->pStart[2],apNode[j]->pEnd,
				ExprLevelCloser(pGen,apOpen,iDepth,(sxi32)SX_ARRAYSIZE(apOpen)));
			if( rc != SXRET_OK ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}else if( apNode[j] && apNode[j]->pOp == 0 && &apNode[j]->pStart[1] < apNode[j]->pEnd
		 && ( apNode[j]->xCode == PH7_CompileYield || apNode[j]->xCode == PH7_CompileThrowExpr
		   || apNode[j]->xCode == PH7_CompileLangConstruct ) ){
			/* ...and so is a `throw`'s, a `print`'s or a construct's (`print $a $b
			 * )`, `?? throw new E "x" )`), and a `yield`'s on each side of its
			 * `=>` */
			rc = PH7_GenProbeListElements(&(*pGen),&apNode[j]->pStart[1],apNode[j]->pEnd,
				apNode[j]->xCode == PH7_CompileYield ? PH7_PROBE_SPLIT_ARROW : 0,
				ExprLevelCloser(pGen,apOpen,iDepth,(sxi32)SX_ARRAYSIZE(apOpen)));
			if( rc != SXRET_OK ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
	}
	return SXRET_OK;
}
/*
 * A by-reference assignment over apNode[0..iTo) whose source opens no variable
 * (`$s = & 1 $o`), or a postfix `++` on a term that is none (`a ++ $i`): php
 * refuses that token before anything after it. When the
 * source is a literal or a name php is still reading as a variable's start
 * (`$s = & "a" $o`), the token at iTo is named wanting it to go on. Answers
 * the slot to name, or -1, with its tail in *pzTail.
 */
static sxi32 ExprRefSourceRefusedBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iTo,const char **pzTail)
{
	sxi32 j,k,iPrev = -1;
	for( j = 0 ; j < iTo ; ++j ){
		const ph7_expr_node *pNode = apNode[j];
		if( pNode == 0 ){
			continue;
		}
		if( (pNode->pOp && pNode->pOp->iOp == EXPR_OP_REF)
		 || ( (pNode->pStart->nType & PH7_TK_AMPER) && iPrev >= 0 && apNode[iPrev]->pOp
		   && (apNode[iPrev]->pStart->nType & PH7_TK_EQUAL) ) ){
			k = j + 1;
			while( k < iTo && apNode[k] == 0 ){
				k++;
			}
			if( k >= iTo ){
				return -1;
			}
			if( PH7_ExprByRefOperandRefused(apNode[k]->pStart,pGen->pEnd) ){
				*pzTail = 0;
				return k;
			}
			if( k + 1 == iTo && apNode[k]->pOp == 0
			 && ( apNode[k]->xCode == PH7_CompileLiteral || apNode[k]->xCode == PH7_CompileSimpleString
			   || apNode[k]->xCode == PH7_CompileString ) ){
				*pzTail = "\"->\" or \"?->\" or \"[\"";
				return iTo;
			}
		}
		if( pNode->pOp && (pNode->pOp->iOp == EXPR_OP_INCR || pNode->pOp->iOp == EXPR_OP_DECR)
		 && iPrev >= 1 && apNode[iPrev]->pOp
		 && (apNode[iPrev]->pOp->iOp == EXPR_OP_INCR || apNode[iPrev]->pOp->iOp == EXPR_OP_DECR)
		 && apNode[iPrev-1] && apNode[iPrev-1]->pOp == 0 && apNode[iPrev-1]->xCode == PH7_CompileVariable ){
			/* `$i ++ ++ 3`: an increment's result is no variable to step again */
			return j;
		}
		if( pNode->pOp && (pNode->pOp->iOp == EXPR_OP_DC || pNode->pOp->iOp == EXPR_OP_ARROW
		                || pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW)
		 && iPrev >= 0 && apNode[iPrev]->pOp == 0 && apNode[iPrev]->xCode == PH7_CompileNumLiteral
		 && (apNode[iPrev]->iFlags & EXPR_NODE_PARENS) == 0 ){
			/* `1 :: b c`: a number takes no member operator, refused at it */
			return j;
		}
		if( pNode->pOp && (pNode->pOp->iOp == EXPR_OP_INCR || pNode->pOp->iOp == EXPR_OP_DECR)
		 && iPrev >= 0 && apNode[iPrev]->pOp == 0 && apNode[iPrev]->xCode
		 && apNode[iPrev]->xCode != PH7_CompileVariable
		 && ( apNode[iPrev]->xCode == PH7_CompileShortArray   /* (a `[...]` literal is a term) */
		   || (apNode[iPrev]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB
		                                       |PH7_TK_COMMA|PH7_TK_COLON|PH7_TK_SEMI)) == 0 )
		 && (apNode[iPrev]->iFlags & EXPR_NODE_PARENS) == 0 ){
			/* `a ++ $i`: a postfix step on a term that is no variable (a name, a
			 * literal) is refused at the `++`, wanting what the operand at its
			 * place would (the tail already in *pzTail) */
			for( k = iPrev - 1 ; k >= 0 && apNode[k] == 0 ; k-- ){
			}
			if( !( k >= 0 && apNode[k]->pOp && ( apNode[k]->pOp->iOp == EXPR_OP_ARROW
			       || apNode[k]->pOp->iOp == EXPR_OP_NULLSAFE_ARROW ) ) ){
				/* `--A--`, `--A::B--`: a PREFIX step before the term still wants it
				 * to become a variable, so the postfix one is named wanting that */
				const ph7_expr_node *pFirst = apNode[iPrev];
				if( k >= 1 && apNode[k]->pOp && apNode[k]->pOp->iOp == EXPR_OP_DC
				 && apNode[k-1] && apNode[k-1]->pOp == 0 ){
					pFirst = apNode[k-1];   /* (the class half of `A::B`) */
				}
				if( pFirst->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				 && (pFirst->pStart[-1].nType & PH7_TK_OP) && pFirst->pStart[-1].pUserData
				 && ( ((const ph7_expr_op *)pFirst->pStart[-1].pUserData)->iOp == EXPR_OP_INCR
				   || ((const ph7_expr_op *)pFirst->pStart[-1].pUserData)->iOp == EXPR_OP_DECR )
				 && ( pFirst != apNode[iPrev] || ExprPrefixStepWantsMember(pGen,apNode[iPrev]) ) ){
					*pzTail = "\"->\" or \"?->\" or \"[\"";
				}
				return j;
			}
		}
		iPrev = j;
	}
	return -1;
}
/*
 * Is the `(` at apNode[iOpen] a `clone (` php's parser has not yet told apart:
 * the clone() call's argument list or the operator's parenthesized operand?
 * Only a comma at its own level (before iTo) decides it is a list -- until
 * then a stray token in it is named wanting nothing (`clone ( $a $b )`). A
 * method named clone (`$o->clone(`) is an ordinary call.
 */
static int ExprCloneParenUndecided(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iOpen,sxi32 iTo)
{
	const ph7_expr_node *pCallee = iOpen > 0 ? apNode[iOpen - 1] : 0;
	sxi32 m,iLvl = 0;
	if( pCallee == 0 || pCallee->pOp || pCallee->pStart->sData.nByte != sizeof("clone")-1
	 || SyStrnicmp(pCallee->pStart->sData.zString,"clone",sizeof("clone")-1) != 0 ){
		return 0;
	}
	if( pCallee->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet) && GenStateTokIsArrowOrDc(&pCallee->pStart[-1]) ){
		return 0;
	}
	for( m = iOpen + 1 ; m < iTo ; m++ ){
		const SyToken *pT;
		if( apNode[m] == 0 || apNode[m]->xCode == PH7_CompileShortArray || apNode[m]->xCode == PH7_CompileShortList ){
			continue;
		}
		pT = apNode[m]->pStart;
		if( pT->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iLvl++;
		}else if( pT->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iLvl--;
		}else if( (pT->nType & PH7_TK_COMMA) && iLvl == 0 ){
			return 0;
		}
	}
	return 1;
}
/*
 * The first assignment over apNode[0..iTo) whose left operand is a lone term
 * that is no variable nor a destructuring list (`FOO = `, `1 += `, `A::K = `,
 * `"s" = `, `array($a) = `): php refuses it
 * at the operator, before anything after it. A member's name (`$o->p = `) is
 * the end of a variable. Answers its slot, or -1, and in *pzTail what the
 * bracket around it wants: a call's `)`, a `[`'s `]`, nothing for a group, the
 * construct's own closer at the top.
 */
static sxi32 ExprAssignToTermBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iTo,const char **pzTail)
{
	sxi32 aOpen[32];
	sxi32 j,iPrev = -1,iPrev2 = -1;
	sxi32 nOpen = 0;
	for( j = 0 ; j < iTo ; ++j ){
		const ph7_expr_node *pNode = apNode[j];
		if( pNode == 0 ){
			continue;
		}
		if( pNode->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( nOpen < (sxi32)SX_ARRAYSIZE(aOpen) ){
				aOpen[nOpen] = j;
			}
			nOpen++;
		}else if( pNode->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			nOpen--;
		}else if( pNode->pOp && pNode->pOp->iPrec == 18
		 && pNode->pOp->iOp != EXPR_OP_REF && iPrev >= 0 && nOpen <= (sxi32)SX_ARRAYSIZE(aOpen) ){
			const ph7_expr_node *pLeft = apNode[iPrev];
			const ph7_expr_node *pBefore = iPrev2 >= 0 ? apNode[iPrev2] : 0;
			if( pLeft->pOp == 0 && pLeft->xCode != PH7_CompileVariable
			 /* (a destructuring target is one too: `list($a) =`, `[$a] =`) */
			 && pLeft->xCode != PH7_CompileList && pLeft->xCode != PH7_CompileShortList
			 && pLeft->xCode != PH7_CompileShortArray
			 && (pLeft->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0
			 && (pLeft->iFlags & EXPR_NODE_PARENS) == 0
			 && !( pBefore && pBefore->pOp && ( pBefore->pOp->iOp == EXPR_OP_ARROW
			       || pBefore->pOp->iOp == EXPR_OP_NULLSAFE_ARROW ) ) ){
				*pzTail = ExprStrayCloser(pGen);
				if( nOpen > 0 ){
					sxi32 iAt = aOpen[nOpen - 1];
					const ph7_expr_node *pBy = iAt > 0 ? apNode[iAt - 1] : 0;
					if( apNode[iAt]->pStart->nType & PH7_TK_OSB ){
						*pzTail = "\"]\"";
					}else{
						*pzTail = ( (apNode[iAt]->pStart->nType & PH7_TK_LPAREN) && pBy
							&& ( (pBy->pOp == 0 && pBy->xCode)
							  || (pBy->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) )
							&& !ExprCloneParenUndecided(pGen,apNode,iAt,j) )
							? "\")\"" : 0;
					}
				}
				return j;
			}
		}
		iPrev2 = iPrev;
		iPrev = j;
	}
	return -1;
}
/*
 * What php's parser refuses among apNode[0..iCloser) before its scanner meets
 * the stray closer at iCloser: a body's error, then a write to a constant
 * (`FOO = 1 )`). Answers SXRET_OK when nothing there is refused.
 */
static sxi32 ExprRefusedBeforeStrayCloser(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iCloser)
{
	const char *zTail = 0;
	sxi32 iAssign, j;
	sxi32 rc = PH7_ExprProbeBodiesBefore(&(*pGen),apNode,iCloser);
	if( rc != SXRET_OK ){
		return rc;
	}
	for( j = 0 ; j + 1 < iCloser ; ++j ){
		if( apNode[j] && apNode[j+1] && apNode[j]->pOp == 0 && apNode[j]->pLeft == 0
		 && (apNode[j]->pStart->nType & PH7_TK_LPAREN) && apNode[j]->pEnd == &apNode[j]->pStart[1]
		 && (apNode[j+1]->pStart->nType & PH7_TK_RPAREN) && apNode[j+1]->pLeft == 0 ){
			/* `new ( ) )`, `f( ( ) ) )`: a group holding nothing is php's error at
			 * its `)`, met before the stray closer (a call's `(` is marked by now) */
			rc = PH7_GenSyntaxError(&(*pGen),apNode[j+1]->pStart,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	{
		/* ...and so is what a group or a call's list read before it holds
		 * (`( $c ? ) )`, `f( 1 + ) )`): each one at this level, in order */
		sxi32 iOpen = -1, iDepth = 0;
		for( j = 0 ; j < iCloser ; ++j ){
			if( apNode[j] == 0 || apNode[j]->pLeft ){
				continue;
			}
			if( (apNode[j]->pStart->nType & PH7_TK_LPAREN) && apNode[j]->pEnd == &apNode[j]->pStart[1] ){
				if( iDepth++ == 0 ){
					iOpen = j;
				}
			}else if( (apNode[j]->pStart->nType & PH7_TK_RPAREN) && iDepth > 0 && --iDepth == 0 && iOpen >= 0 ){
				SyToken *pIn = &apNode[iOpen]->pStart[1], *pClose = apNode[j]->pStart;
				if( pIn < pClose ){
					rc = (apNode[iOpen]->pOp && apNode[iOpen]->pOp->iOp == EXPR_OP_FUNC_CALL)
						? PH7_GenProbeListElements(&(*pGen),pIn,pClose,PH7_PROBE_SPLIT_COMMA|PH7_PROBE_LABELS,"\")\"")
						: PH7_GenProbeExprSyntax(&(*pGen),pIn,pClose,0);
					if( rc != SXRET_OK ){
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
				iOpen = -1;
			}
		}
	}
	iAssign = ExprAssignToTermBefore(&(*pGen),apNode,iCloser,&zTail);
	if( iAssign < 0 ){
		return SXRET_OK;
	}
	rc = PH7_GenSyntaxError(&(*pGen),apNode[iAssign]->pStart,zTail);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * The first `:` over apNode[0..iTo) that no `?` and no named argument's label
 * opened (`f ( : a 1`): php's parser stops on it before two operands side by
 * side after it. Answers its slot, or -1.
 */
static sxi32 ExprStrayColonBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iTo)
{
	sxi32 j;
	for( j = 0 ; j < iTo ; ++j ){
		if( apNode[j] && apNode[j]->pEnd == &apNode[j]->pStart[1]
		 && (apNode[j]->pStart->nType & PH7_TK_COLON) && ExprColonIsStray(pGen,apNode[j]->pStart) ){
			return j;
		}
	}
	return -1;
}
/*
 * Is the operand ending just before apNode[iCur] a name, a literal or a class
 * constant that a PREFIX `++`/`--` opened? php's grammar reads the step's
 * operand as a variable, and a name or literal is only the start of one
 * (`X->y`, `"s"[0]`, `A::B[0]`), so the parser is still waiting for the
 * dereference when the next token comes.
 */
static int ExprIncDecAwaitsVariable(ph7_expr_node **apNode,sxi32 iCur)
{
	sxi32 k = iCur - 1;
	ph7_expr_node *pAtom;
	while( k >= 0 && apNode[k] == 0 ){
		k--;
	}
	if( k < 0 ){
		return 0;
	}
	pAtom = apNode[k];
	if( pAtom->pOp || (pAtom->iFlags & EXPR_NODE_PARENS) || pAtom->xCode == 0
	 || ( pAtom->xCode != PH7_CompileLiteral && pAtom->xCode != PH7_CompileSimpleString
	   && pAtom->xCode != PH7_CompileString ) ){
		return 0;
	}
	/* back over `A ::` in front of a class constant */
	for( k-- ; k >= 0 && apNode[k] == 0 ; k-- ){}
	if( k >= 1 && apNode[k]->pOp && apNode[k]->pOp->iOp == EXPR_OP_DC && apNode[k]->pLeft == 0 ){
		for( k-- ; k >= 0 && apNode[k] == 0 ; k-- ){}
		if( k < 0 || apNode[k]->pOp || apNode[k]->xCode != PH7_CompileLiteral ){
			return 0;
		}
		for( k-- ; k >= 0 && apNode[k] == 0 ; k-- ){}
	}
	return k >= 0 && apNode[k]->pOp && apNode[k]->pLeft == 0 && apNode[k]->pRight == 0
		&& (apNode[k]->pOp->iOp == EXPR_OP_INCR || apNode[k]->pOp->iOp == EXPR_OP_DECR);
}
static sxi32 ExprFirstAdjacentOperand(ph7_expr_node **apNode,sxi32 nToken,int *pbInQuesty)
{
	sxi32 iPrevTerm = -1;
	sxi32 iDepth = 0;
	sxi32 nQuesty = 0;
	sxi32 iCur;
	*pbInQuesty = 0;
	for( iCur = 0 ; iCur < nToken ; ++iCur ){
		if( apNode[iCur] == 0 ){
			continue;
		}
		if( (apNode[iCur]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB))
		 && apNode[iCur]->pLeft == 0
		 && apNode[iCur]->xCode != PH7_CompileShortArray
		 && apNode[iCur]->xCode != PH7_CompileShortList ){
			iDepth++;
			iPrevTerm = -1;
			continue;
		}
		if( (apNode[iCur]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB))
		 && apNode[iCur]->pLeft == 0 ){
			if( (apNode[iCur]->pStart->nType & PH7_TK_RPAREN) && iCur > 0 && apNode[iCur-1]
			 && (apNode[iCur-1]->pStart->nType & PH7_TK_LPAREN) && apNode[iCur-1]->pOp == 0
			 && !(iCur >= 2 && apNode[iCur-2] && ExprTokenEndsOperand(&apNode[iCur-1]->pStart[-1])) ){
				/* (a call's `( )`, its operator not marked yet, is no group) */
				/* `() f`: an empty group is php's error at its `)`, met first (the
				 * paren pass names it) */
				return -1;
			}
			iDepth--;
			iPrevTerm = iDepth == 0 ? iCur : -1;
			continue;
		}
		if( iDepth > 0 ){
			continue;
		}
		if( apNode[iCur]->pOp && apNode[iCur]->pOp->iOp == EXPR_OP_QUESTY && apNode[iCur]->pLeft == 0 ){
			nQuesty++;
		}else if( (apNode[iCur]->pStart->nType & PH7_TK_COLON) && nQuesty > 0 ){
			nQuesty--;
		}
		if( apNode[iCur]->pOp == 0 && apNode[iCur]->xCode != 0 ){
			if( iPrevTerm >= 0 ){
				*pbInQuesty = nQuesty > 0;
				return iCur;
			}
			iPrevTerm = iCur;
		}else if( iPrevTerm >= 0 && iPrevTerm == iCur - 1 && apNode[iCur]->pOp && apNode[iCur]->pLeft == 0
		       && (apNode[iCur]->pOp->iOp == EXPR_OP_INCR || apNode[iCur]->pOp->iOp == EXPR_OP_DECR) ){
			/* a `++`/`--` straight after a term is its postfix, and the term goes
			 * on: `$x -- $x` is two operands side by side to php (a second one,
			 * `$i ++ --`, is its own error) */
		}else{
			iPrevTerm = -1;
		}
	}
	return -1;
}
 /*
  * Create an expression tree from an array of tokens.
  * If successful, the root of the tree is stored in apNode[0].
  * When errors,PH7 take care of generating the appropriate error message.
  */
/*
 * A binary operator node this table folds before a `=&` (precedence 5 to 12,
 * a comparison included), not parenthesised: one whose right operand a bind
 * written after it takes as its target (ExprMakeTree's EXPR_OP_REF arm).
 */
static int ExprRefHostOperator(const ph7_expr_node *pNode)
{
	return pNode && pNode->pOp && pNode->pLeft && pNode->pRight
		&& pNode->pOp->iPrec >= 5 && pNode->pOp->iPrec <= 12
		&& pNode->pOp->iOp != EXPR_OP_INSTOF && pNode->pOp->iOp != EXPR_OP_REF
		&& (pNode->iFlags & EXPR_NODE_PARENS) == 0;
}
 static sxi32 ExprMakeTree(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 nToken)
 {
	 /* The binary passes, tightest first. php 8 put `.` BELOW `+`/`-` and the
	  * shifts (`"a" . 1 + 2` is "a3") and 8.5's `|>` below `.`, with both above
	  * the comparisons: `.` has a level of its own (6) and `|>` shares the shifts'
	  * level but is linked in a pass of its own (the -9), after `.`. */
	 static const sxi32 aBinPass[] = { 7, 8, 9, 6, -9, 10, 11, 12, 13, 14, 15, 16 };
	 sxi32 iPass,bPipePass;
	 sxi32 i,iLeft,iRight;
	 ph7_expr_node *pNode;
	 ph7_expr_node *pSuppress;
	 ph7_expr_node *pUnOuter = 0;
	 sxi32 iCur;
	 sxi32 rc;
	 if( PH7_GenStackExhausted(pGen,0) ){
		 return SXERR_ABORT;
	 }
	 if( nToken <= 0 || (nToken == 1 && apNode[0]->xCode) ){
		 /* TICKET 1433-17: self evaluating node */
		 return SXRET_OK;
	 }
	 /* Two OPERANDS side by side are php's parse error at the second one, ahead
	  * of anything the passes below would say about tokens further on (`$a $b ? 1
	  * : 2` names the `$b`, not the `?`): php's parser reads left to right, and no
	  * operator ever joins two terms that nothing stands between. */
	 {
		 int bInQuesty;
		 iCur = ExprFirstAdjacentOperand(apNode,nToken,&bInQuesty);
		 if( iCur >= 0 ){
			 /* (a write to a constant before them is refused first, `FOO = 1 2`) */
			 const char *zTail = bInQuesty ? 0 : ExprStrayCloser(pGen);
			 sxi32 iAssign = ExprAssignToTermBefore(&(*pGen),apNode,iCur,&zTail);
			 sxi32 iColon;
			 if( iAssign >= 0 ){
				 iCur = iAssign;
			 }else{
				 iAssign = ExprRefSourceRefusedBefore(&(*pGen),apNode,iCur,&zTail);
				 if( iAssign >= 0 ){
					 iCur = iAssign;
				 }
			 }
			 iColon = ExprStrayColonBefore(&(*pGen),apNode,iCur);
			 if( iColon >= 0 ){
				 /* (`( : a 1 )`: the colon no `?` opened is php's error first) */
				 iCur = iColon;
				 zTail = ExprNoNodeTail(pGen,apNode[iColon]->pStart,ExprTokenEndsOperand(&apNode[iColon]->pStart[-1]));
			 }else if( (iAssign < 0 || zTail == 0) && ExprIncDecAwaitsVariable(apNode,iCur) ){
				 /* `--X 1`, `++"s" 1`, `--A::B 1`: a prefix step is still waiting
				  * for its name or literal to become a variable, so php's parser
				  * names the next token wanting the dereference */
				 zTail = "\"->\" or \"?->\" or \"[\"";
			 }
			 rc = PH7_ExprProbeBodiesBefore(&(*pGen),apNode,iCur);
			 if( rc != SXRET_OK ){
				 return rc;
			 }
			 rc = PH7_GenSyntaxError(&(*pGen),apNode[iCur]->pStart,zTail);
			 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		 }
	 }
	 /* Process expressions enclosed in parenthesis first */
	 for( iCur =  0 ; iCur < nToken ; ++iCur ){
		 sxi32 iNest;
		 /* Note that, we use strict comparison here '!=' instead of the bitwise and '&' operator
		  * since the LPAREN token can also be an operator [i.e: Function call].
		  */
		 if( apNode[iCur] == 0 || apNode[iCur]->pStart->nType != PH7_TK_LPAREN ){
			 continue;
		 }
		 iNest = 1;
		 iLeft = iCur;
		 /* Find the closing parenthesis */
		 iCur++;
		 while( iCur < nToken ){
			 if( apNode[iCur] ){
				 if( apNode[iCur]->pStart->nType & PH7_TK_RPAREN /* ')' */){
					 /* Decrement nesting level */
					 iNest--;
					 if( iNest <= 0 ){
						 break;
					 }
				 }else if( apNode[iCur]->pStart->nType & PH7_TK_LPAREN /* '(' */ ){
					 /* Increment nesting level */
					 iNest++;
				 }
			 }
			 iCur++;
		 }
		 if( iCur - iLeft == 1 && iCur < nToken
		  && !( iLeft > 0 && apNode[iLeft-1] && apNode[iLeft-1]->pOp && apNode[iLeft-1]->pLeft == 0
		     && ( apNode[iLeft-1]->pOp->iOp == EXPR_OP_ARROW || apNode[iLeft-1]->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
		       || apNode[iLeft-1]->pOp->iOp == EXPR_OP_DC ) ) ){
			 /* `()` holding nothing: a grouping paren always holds an expression,
			 * so php's parser names the `)` (`();`, `if (()) {}`, `f(())`) -- but
			 * after `->` it wanted the member's name, and names the `(` (below) */
			 rc = PH7_GenSyntaxError(&(*pGen),apNode[iCur]->pStart,0);
			 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		 }
		 if( iCur - iLeft > 1 ){
			 sxi32 j;
			 /* Recurse and process this expression. Inside a grouping paren php
			  * still wants an operator or the `)`, too many tokens to list: a
			  * stray token there carries no "expecting" tail. */
			 const char *zSaveCloser = pGen->zClauseCloser;
			 int nSaveCommaOk = pGen->nCommaExprOk;
			 sxi32 iComma = -1;
			 if( !( iLeft > 0 && apNode[iLeft-1] && apNode[iLeft-1]->pOp && apNode[iLeft-1]->pLeft == 0
			     && ( apNode[iLeft-1]->pOp->iOp == EXPR_OP_ARROW || apNode[iLeft-1]->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
			       || apNode[iLeft-1]->pOp->iOp == EXPR_OP_DC ) ) ){
				 /* `($a, $b)`, `(a: 1)`: a group holds ONE expression, even in a
				  * for() clause whose own list takes commas. php's parser reads
				  * what stands before the group's first comma or stray `:`, then
				  * names it. */
				 iComma = ExprFirstStrayMark(apNode,iLeft + 1,iCur,1);
			 }
			 pGen->zClauseCloser = 0;
			 pGen->nCommaExprOk = 0;
			 rc = iComma == iLeft + 1 ? SXRET_OK
				 : ExprMakeTree(&(*pGen),&apNode[iLeft + 1],(iComma >= 0 ? iComma : iCur) - iLeft - 1);
			 pGen->zClauseCloser = zSaveCloser;
			 pGen->nCommaExprOk = nSaveCommaOk;
			 if( rc == SXRET_OK && iComma >= 0 ){
				 rc = PH7_GenSyntaxError(&(*pGen),apNode[iComma]->pStart,0);
				 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			 }
			 if( rc != SXRET_OK ){
				 return rc;
			 }
			 /* Mark the subtree root as coming from an explicit parenthesised
			  * group. Consumed by the ** precedence-5 phase so it does not
			  * hoist a unary operator that the user explicitly isolated.
			  * A spread mark on the '(' itself — `...($expr)` flags the paren
			  * node at extraction — must survive onto the root too, or the
			  * group's free below silently drops the unpacking. */
			 for( j = iLeft + 1 ; j < iCur ; ++j ){
				 if( apNode[j] ){
					 if( (apNode[j]->iFlags & EXPR_NODE_PARENS)
					  && (apNode[j]->iFlags & EXPR_NODE_PAREN_EXTRA) != EXPR_NODE_PAREN_EXTRA ){
						 apNode[j]->iFlags += 1 << EXPR_NODE_PAREN_SHIFT;
					 }
					 apNode[j]->iFlags |= EXPR_NODE_PARENS
						 | (apNode[iLeft]->iFlags & EXPR_NODE_SPREAD);
					 break;
				 }
			 }
		 }
		 /* Drop the enclosing delimiters; the extraction set frees them. */
		 apNode[iLeft] = 0;
		 apNode[iCur] = 0;
	 }
	  /* Process expressions enclosed in braces */
	 for( iCur =  0 ; iCur < nToken ; ++iCur ){
		 sxi32 iNest;
		 /* Note that, we use strict comparison here '!=' instead of the bitwise and '&' operator
		  * since the OCB '{' token can also be an operator [i.e: subscripting].
		  */
		 if( apNode[iCur] == 0 || apNode[iCur]->pStart->nType != PH7_TK_OCB ){
			 continue;
		 }
		 iNest = 1;
		 iLeft = iCur;
		 /* Find the closing parenthesis */
		 iCur++;
		 while( iCur < nToken ){
			 if( apNode[iCur] ){
				 if( apNode[iCur]->pStart->nType & PH7_TK_CCB/*'}'*/){
					 /* Decrement nesting level */
					 iNest--;
					 if( iNest <= 0 ){
						 break;
					 }
				 }else if( apNode[iCur]->pStart->nType & PH7_TK_OCB /*'{'*/ ){
					 /* Increment nesting level */
					 iNest++;
				 }
			 }
			 iCur++;
		 }
		 if( iCur - iLeft > 1 ){
			 /* Recurse and process this expression */
			 rc = ExprMakeTree(&(*pGen),&apNode[iLeft + 1],iCur - iLeft - 1);
			 if( rc != SXRET_OK ){
				 return rc;
			 }
			 if( apNode[iLeft + 1] && apNode[iLeft]->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			  && (apNode[iLeft]->pStart[-1].nType & PH7_TK_OP) && apNode[iLeft]->pStart[-1].pUserData
			  && ((const ph7_expr_op *)apNode[iLeft]->pStart[-1].pUserData)->iOp == EXPR_OP_DC
			  && !( iCur < nToken && apNode[iCur] && PH7_ExprTokenInStream(pGen,&apNode[iCur]->pStart[1])
			     && (apNode[iCur]->pStart[1].nType & PH7_TK_LPAREN) ) ){
				 /* `C::{$k}`: the braces make the name a VALUE naming a constant,
				  * where `C::$k` is a static property (`C::{$m}()` stays a method's) */
				 apNode[iLeft + 1]->iFlags |= EXPR_NODE_BRACED;
			 }
		 }
		 /* Drop the enclosing delimiters; the extraction set frees them. */
		 apNode[iLeft] = 0;
		 apNode[iCur] = 0;
	 }
	 /* Handle postfix [i.e: function call,subscripting,member access] operators with precedence 2 */
	 iLeft = -1;
	 for( iCur = 0 ; iCur < nToken ; ++iCur ){
		 if( apNode[iCur] == 0 ){
			 continue;
		 }
		 pNode = apNode[iCur];
		 if( pNode->xCode == PH7_CompileAnnonClass ){
			 /* PHP 8.4: an anonymous class is as dereferencable as `new C()` --
			  * `new class {…}->m()`, `new class(1) {…}->p`, `new class {…}()`.
			  * Its constructor arguments sit INSIDE the one term ExprAssembleAnnonClass
			  * delimited, so the call fold below never sees them; fold the `new` in
			  * front of it here instead, before a trailing postfix operator binds.
			  * Left for the prefix pass, `->` reached the bare class term and
			  * refused it as "Expecting a variable as left operand". */
			 sxi32 iNew = iCur - 1;
			 while( iNew >= 0 && apNode[iNew] == 0 ){
				 iNew--;
			 }
			 if( iNew >= 0 && apNode[iNew]->pOp
				 && apNode[iNew]->pOp->iOp == EXPR_OP_NEW
				 && apNode[iNew]->pLeft == 0 ){
				 apNode[iNew]->pLeft = pNode;
				 apNode[iCur] = apNode[iNew];
				 apNode[iNew] = 0;
				 pNode = apNode[iCur];
			 }
		 }
		 if( pNode->pOp && pNode->pOp->iPrec == 2 && pNode->pLeft == 0  ){
			 if( pNode->pOp->iOp == EXPR_OP_FUNC_CALL ){
				 if( iLeft >= 0 && ExprNotDereferencable(apNode[iLeft],EXPR_OP_FUNC_CALL) ){
					 return ExprRefuseDereference(pGen,pNode);
				 }
				 /* Collect function arguments */
				 sxi32 iPtr = 0;
				 sxi32 nFuncTok = 0;
				 while( nFuncTok + iCur < nToken ){
					 ph7_expr_node *pTok = apNode[nFuncTok+iCur];
					 /* Count only raw, unlinked paren tokens. A '(' that has already
					  * been folded into a subtree (a nested call collapsed inside a
					  * parenthesised group, e.g. `(f())->m()`) still carries the
					  * LPAREN bit on its pStart while its matching ')' has been
					  * nulled, so counting it here would over-count and never find
					  * this call's own ')'. A processed node has pLeft set. */
					 if( pTok && pTok->pLeft == 0 ){
						 if( pTok->pStart->nType & PH7_TK_LPAREN /*'('*/ ){
							 iPtr++;
						 }else if ( pTok->pStart->nType & PH7_TK_RPAREN /*')'*/){
							 iPtr--;
							 if( iPtr <= 0 ){
								 break;
							 }
						 }
					 }
					 nFuncTok++;
				 }
				 if( nFuncTok + iCur >= nToken ){
					 /* Syntax error */
					 rc = PH7_GenCompileError(pGen,E_PARSE,pNode->pStart->nLine,"Missing right parenthesis ')'");
					 if( rc != SXERR_ABORT ){
						 rc = SXERR_SYNTAX;
					 }
					 return rc;
				 }
				 if(  iLeft < 0 || !NODE_ISTERM(iLeft) /*|| ( apNode[iLeft]->pOp && apNode[iLeft]->pOp->iPrec != 2)*/ ){
					 /* Syntax error */
					 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,"Invalid function name");
					 if( rc != SXERR_ABORT ){
						 rc = SXERR_SYNTAX;
					 }
					 return rc;
				 }
				 if( nFuncTok > 1 ){
					 /* Process function arguments */
					 rc = ExprProcessFuncArguments(&(*pGen),pNode,&apNode[iCur+1],nFuncTok-1);
					 if( rc != SXRET_OK ){
						 return rc;
					 }
				 }
				 /* Link the node to the tree */
				 pNode->pLeft = apNode[iLeft];
				 apNode[iLeft] = 0;
				 for( iPtr = 1; iPtr <= nFuncTok ; iPtr++ ){
					 apNode[iCur+iPtr] = 0;
				 }
				 /* PHP 8.4: `new ClassName(args)` may be the left operand of a
				  * postfix operator without wrapping parens — `new C()->m()`
				  * means `(new C())->m()`, not `new (C()->m())`. If this call's
				  * callee is immediately preceded by a `new` operator, fold the
				  * constructor call into that new-node NOW, before the postfix
				  * operators bind, and relocate the completed new-node onto this
				  * call slot so a trailing ->/::/[]/call picks it up as its left
				  * operand. `new C` without a constructor-arg '(' never reaches
				  * this branch, so it keeps the legacy precedence-1 path (and
				  * `new C->m()` stays a parse error, like PHP). */
				 {
					 sxi32 iNew = iLeft - 1;
					 while( iNew >= 0 && apNode[iNew] == 0 ){
						 iNew--;
					 }
					 if( iNew >= 0 && apNode[iNew]->pOp
						 && apNode[iNew]->pOp->iOp == EXPR_OP_NEW
						 && apNode[iNew]->pLeft == 0 ){
						 apNode[iNew]->pLeft = pNode; /* new -> ClassName(args) */
						 apNode[iCur] = apNode[iNew]; /* relocate onto the call slot */
						 apNode[iNew] = 0;
						 pNode = apNode[iCur];
					 }
				 }
			 }else if (pNode->pOp->iOp == EXPR_OP_SUBSCRIPT ){
				 /* Subscripting */
				 sxi32 iArrTok = iCur + 1;
				 sxi32 iNest = 1;
				 if( iLeft >= 0 && apNode[iLeft] && (ExprNotDereferencable(apNode[iLeft],EXPR_OP_SUBSCRIPT)
				  || ExprNewOperandNotDereferencable(apNode,iLeft)) ){
					 return ExprRefuseDereference(pGen,pNode);
				 }
				 /* php's `dereferencable` list has `'(' expr ')'` in it, so WHATEVER a
				  * parenthesised group evaluates to may be subscripted:
				  * `((array)$o)['k']`, `((string)$s)[1]`, `(clone $o)[0]`, `(1+2)[0]`,
				  * `(1)[0]`. The base test below is a whitelist of node SHAPES, and no
				  * shape describes "the user wrote parentheses", so every such group
				  * whose root was not already a term or a postfix chain was refused as
				  * `Invalid array name` — a compile fatal on source php runs. The `->`
				  * branch further down reads the same flag for the same reason. */
				 if( !(iLeft >= 0 && apNode[iLeft] && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS))
					 && ( iLeft < 0 || apNode[iLeft] == 0 || (apNode[iLeft]->pOp == 0 && (apNode[iLeft]->xCode != PH7_CompileVariable &&
					 apNode[iLeft]->xCode != PH7_CompileSimpleString && apNode[iLeft]->xCode != PH7_CompileString &&
					 /* A CONSTANT is a valid subscript base too: `const X=[1,2]; X[0]`.
					  * It was the one base php accepts that this whitelist omitted, so
					  * subscripting a global constant raised "Invalid array name" while
					  * the class-constant form (C::X[0]) and the via-variable detour both
					  * worked. */
					 apNode[iLeft]->xCode != PH7_CompileLiteral &&
					 apNode[iLeft]->xCode != PH7_CompileArray && apNode[iLeft]->xCode != PH7_CompileShortArray ) ) ||
					 ( apNode[iLeft]->pOp && apNode[iLeft]->pOp->iPrec != 2 /* postfix */
						 /* PHP 8.4: a folded `new C()` (precedence-1 op) is a valid
						  * subscript base — `new C()[0]` means `(new C())[0]`. */
						 && apNode[iLeft]->pOp->iOp != EXPR_OP_NEW ) ) ){
						 /* Syntax error */
						 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,"Invalid array name");
						 if( rc != SXERR_ABORT ){
							 rc = SXERR_SYNTAX;
						 }
						 return rc;
				 }
				 /* Collect index tokens */
				 while( iArrTok < nToken ){
					 if( apNode[iArrTok] ){
						 if( apNode[iArrTok]->pOp && apNode[iArrTok]->pOp->iOp == EXPR_OP_SUBSCRIPT &&  apNode[iArrTok]->pLeft == 0){
							 /* Increment nesting level */
							 iNest++;
						 }else if( apNode[iArrTok]->pStart->nType & PH7_TK_CSB /*']'*/){
							 /* Decrement nesting level */
							 iNest--;
							 if( iNest <= 0 ){
								 break;
							 }
						 }
					 }
					 ++iArrTok;
				 }
				 if( iArrTok > iCur + 1 ){
					 /* php: a stray token in a subscript index is `... expecting "]"`. */
					 const char *zSaveIdx = pGen->zClauseCloser;
					 pGen->zClauseCloser = "\"]\"";
					 /* Recurse and process this expression */
					 rc = ExprMakeTree(&(*pGen),&apNode[iCur+1],iArrTok - iCur - 1);
					 pGen->zClauseCloser = zSaveIdx;
					 if( rc != SXRET_OK ){
						 return rc;
					 }
					 /* Link the node to it's index */
					 SySetPut(&pNode->aNodeArgs,(const void *)&apNode[iCur+1]);
				 }
				 /* Link the node to the tree */
				 pNode->pLeft = apNode[iLeft];
				 pNode->pRight = 0;
				 apNode[iLeft] = 0;
				 for( iNest = iCur + 1 ; iNest <= iArrTok ; ++iNest ){
					 apNode[iNest] = 0;
				 }
			 }else{
				 /* Member access operators [i.e: '->','::'] */
				  iRight = iCur + 1;
				 while( iRight < nToken && apNode[iRight] == 0 ){
					 iRight++;
				 }
				 if( iRight >= nToken && pNode->pOp->iOp == EXPR_OP_DC
				  && ExprDcInNewReference(pGen,pNode->pStart) ){
					 /* `new E :: ;`: php wants the static property's variable */
					 rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,&pNode->pStart[1]) ? &pNode->pStart[1] : 0,
						 "variable or \"$\"");
					 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				 }
				 if( iLeft >= 0 && NODE_ISTERM(iLeft) && apNode[iLeft]->pOp == 0
				  && apNode[iLeft]->xCode == PH7_CompileNumLiteral && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0 ){
					 /* `2 -> ;`: a number takes no member operator at all */
					 return ExprRefuseDereference(pGen,pNode);
				 }
				 if( iLeft >= 0 && NODE_ISTERM(iLeft) && ExprNotDereferencable(apNode[iLeft],pNode->pOp->iOp) ){
					 /* `__LINE__ :: ;`: an operand that takes no member operator is
					  * refused at the operator, before the name it lacks */
					 return ExprRefuseDereference(pGen,pNode);
				 }
				 if( iLeft >= 0 && NODE_ISTERM(iLeft) && !ExprNewOperandNotDereferencable(apNode,iLeft)
				  && (iRight >= nToken || !NODE_ISTERM(iRight)
				   || (pNode->pStart[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_DOLLAR|PH7_TK_OCB)) == 0) ){
					 /* No member name after the operator (`$a->;`, `$a->5`, `$a->(1)`,
					  * `A::[0]`): php's parse error at the token in the name's place --
					  * after `->` wanting a name, a variable or a braced expression,
					  * after `::` naming no expectation. */
					 SyToken *pBad = &pNode->pStart[1];   /* the token after the operator, a bracket included */
					 if( (pBad->nType & PH7_TK_OCB) && PH7_ExprTokenInStream(pGen,&pBad[1])
					  && (pBad[1].nType & PH7_TK_CCB) ){
						 /* `$a->{}`: the braces want an expression, and php names their `}` */
						 rc = PH7_GenSyntaxError(pGen,&pBad[1],0);
						 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					 }
					 rc = PH7_GenSyntaxError(pGen,pBad,pNode->pOp->iOp == EXPR_OP_DC ? 0
						 : "identifier or variable or \"{\" or \"$\"");
					 if( rc != SXERR_ABORT ){
						 rc = SXERR_SYNTAX;
					 }
					 return rc;
				 }
				 if( iRight >= nToken || iLeft < 0 || !NODE_ISTERM(iRight) || !NODE_ISTERM(iLeft) ){
					 /* No object or class before the operator (`$x = -> d`, `f(?-> d)`):
					  * php's parser names the operator itself, wanting what its position
					  * wanted with nothing read (`[-> d]` its `]`). */
					 rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprNoNodeTail(pGen,pNode->pStart,0));
					 if( rc != SXERR_ABORT ){
						 rc = SXERR_SYNTAX;
					 }
					 return rc;
				 }
				 if( ExprNotDereferencable(apNode[iLeft],pNode->pOp->iOp) ){
					 return ExprRefuseDereference(pGen,pNode);
				 }
				 if( ExprNewOperandNotDereferencable(apNode,iLeft)
				  && !(pNode->pOp->iOp == EXPR_OP_DC && apNode[iRight]->pOp == 0
				       && apNode[iRight]->xCode == PH7_CompileVariable
				       && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0) ){
					 /* `new C::$s` is a new_variable; after `new C::` php wants the
					  * variable, and a group takes no `::` at all. */
					 if( pNode->pOp->iOp == EXPR_OP_DC && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0 ){
						 rc = PH7_GenSyntaxError(pGen,apNode[iRight]->pStart,"variable or \"$\"");
						 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					 }
					 return ExprRefuseDereference(pGen,pNode);
				 }
				 /* Validate the left operand BEFORE linking it. The refusal below
				  * used to be reached with the operand already installed as
				  * pNode->pLeft AND still standing in apNode[], which the recursive
				  * release then freed twice -- a heap-use-after-free `1->x;`,
				  * `"s"->x;` and `[1]->x;` all reached. Nothing owns a node through
				  * a tree any more (PH7_ExprFreeTree), so the order is no longer
				  * load-bearing; it is kept because refusing before mutating is the
				  * clearer shape either way. */
				 if( (pNode->pOp->iOp == EXPR_OP_ARROW /*'->'*/ || pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW /*'?->'*/)
					 && apNode[iLeft]->pOp == 0 &&
					 apNode[iLeft]->xCode != PH7_CompileVariable &&
					 /* A PARENTHESISED group is php's `( expr )` dereferencable: whatever it
					  * evaluates to may be reached through `->`, which is how the closure
					  * idioms are written — `(function(){ … })->bindTo($o)`,
					  * `(fn() => …)->call($o)`, `(match($k){ … })->m()`. PHL refused all of
					  * them as "Expecting a variable as left operand", a compile fatal on
					  * valid php, because a literal TERM carries no operator. */
					 (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0 &&
					 /* php's `dereferencable` also covers the SCALAR forms — a quoted
					  * string (interpolated or not) and an array literal — plus a
					  * CONSTANT, and it runs them: `"s"->p` warns `Attempt to read
					  * property "p" on string` and yields null, `"s"->m()` is the
					  * member-function Error. Refusing them at COMPILE time killed the
					  * whole file instead. */
					 apNode[iLeft]->xCode != PH7_CompileSimpleString &&
					 apNode[iLeft]->xCode != PH7_CompileString &&
					 apNode[iLeft]->xCode != PH7_CompileLiteral &&
					 apNode[iLeft]->xCode != PH7_CompileArray &&
					 apNode[iLeft]->xCode != PH7_CompileShortArray ){
						 /* Syntax error */
						 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,
							 "'%z': Expecting a variable as left operand",&pNode->pOp->sOp);
						 if( rc != SXERR_ABORT ){
							 rc = SXERR_SYNTAX;
						 }
						 return rc;
				 }
				 /* Link the node to the tree */
				 pNode->pLeft = apNode[iLeft];
				 pNode->pRight = apNode[iRight];
				 apNode[iLeft] = apNode[iRight] = 0;
			 }
		 }
		 iLeft = iCur;
	 }
	 /* Handle the prefix (new, clone) operators. Walk RIGHT to LEFT: both take the
	  * operand on their right, so a nested one has to be linked before the outer
	  * sees it. Left-to-right, `clone new Q` reached the still-unlinked `new` node —
	  * not a term yet — and answered php's own valid source with the compile fatal
	  * "'clone': Expecting class constructor call". `clone new Q()` worked only
	  * because the postfix pass folds a constructor CALL into its new-node early. */
	 for( iCur = nToken - 1 ; iCur >= 0 ; --iCur ){
		 if( apNode[iCur] == 0 ){
			 continue;
		 }
		 pNode = apNode[iCur];
		 if( pNode->pOp && pNode->pOp->iPrec == 1 && pNode->pLeft == 0 ){
			 SyToken *pToken;
			 /* Get the left node */
			 iLeft = iCur + 1;
			 while( iLeft < nToken && apNode[iLeft] == 0 ){
				 iLeft++;
			 }
			 {
				 /* An operand right before the operator (`$x new match(1){}`, `E new
				  * throw`): php's parser stops on the `new`/`clone` itself */
				 sxi32 iPrev = iCur - 1;
				 while( iPrev >= 0 && apNode[iPrev] == 0 ){
					 iPrev--;
				 }
				 if( iPrev >= 0 && NODE_ISTERM(iPrev)
				  && pNode->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				  && ExprTokenEndsOperand(&pNode->pStart[-1]) ){
					 /* (the term must END right there: a ternary's `:` is no operand,
					  * `$a ?: new X`) */
					 rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprStrayCloser(pGen));
					 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				 }
			 }
			 if( pNode->pOp->iOp == EXPR_OP_CLONE && iLeft < nToken
			  && ( (apNode[iLeft]->pOp && apNode[iLeft]->pLeft == 0
			     && (apNode[iLeft]->pOp->iPrec == 3 || apNode[iLeft]->pOp->iPrec == 4))
			    || (NODE_ISTERM(iLeft) && ExprPostfixStepFollows(apNode,nToken,iLeft)) ) ){
				 /* `clone -$b`, `clone (int)$o`, `clone $i++`: php's operand is a whole
				  * unary expression, so the clone is linked once the unary pass has
				  * built it (below) */
				 continue;
			 }
			 if( iLeft >= nToken || !NODE_ISTERM(iLeft) ){
				 /* Nothing it takes after it (`clone public $o`): php names what
				  * stands there, `new` wanting a class */
				 rc = PH7_GenSyntaxError(pGen,iLeft < nToken ? apNode[iLeft]->pStart
					 : PH7_ExprTokenInStream(pGen,&pNode->pStart[1]),
					 pNode->pOp->iOp == EXPR_OP_NEW ? "\"class\"" : 0);
				 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			 }
			 /* Make sure the operand are of a valid type. CLONE takes ANY expression —
			  * php's grammar is `clone expr`, and what that expression evaluates to is a
			  * RUNTIME question: a non-object operand is php's catchable
			  * `clone(): Argument #1 ($object) must be of type object, %s given`, which
			  * OP_CLONE already raises. The whitelist that used to sit here (a variable,
			  * or any operator node) refused `clone 5`, `clone []`, `clone null` and
			  * `clone match(…){…}` at COMPILE time — the first three with a diagnostic php
			  * never prints, the last on source php runs. NEW keeps its own, because its
			  * operand is a class-name REFERENCE, not a value. */
			 if( pNode->pOp->iOp != EXPR_OP_CLONE ){
				 /* New */
				 if( apNode[iLeft]->pOp && apNode[iLeft]->pOp->iOp == EXPR_OP_NEW
					 && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0 ){
					 /* `new new C()` — the operand of `new` is a class-name
					  * reference and cannot itself be an unparenthesized `new`
					  * expression (PHP parse error). The postfix pass folds
					  * `new C()` into a completed term, so guard against the
					  * outer `new` accepting it here. `new (new C())` is allowed
					  * (the inner is a parenthesized group). */
					 pToken = apNode[iLeft]->pStart;
					 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,
						 "'%z': Unexpected token '%z', expecting literal, variable or constructor call",
						 &pNode->pOp->sOp,&pToken->sData);
					 if( rc != SXERR_ABORT ){
						 rc = SXERR_SYNTAX;
					 }
					 return rc;
				 }
				 /* A parenthesised operand is php's `new (expr)`: any expression. */
				 if( apNode[iLeft]->pOp == 0 && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0 ){
					 ProcNodeConstruct xCons = apNode[iLeft]->xCode;
					 if( xCons != PH7_CompileVariable && xCons != PH7_CompileLiteral && xCons != PH7_CompileSimpleString
						 && xCons != PH7_CompileAnnonClass){
						 pToken = apNode[iLeft]->pStart;
						 /* Syntax error */
						 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,
							 "'%z': Unexpected token '%z', expecting literal, variable or constructor call",
							 &pNode->pOp->sOp,&pToken->sData);
						 if( rc != SXERR_ABORT ){
							 rc = SXERR_SYNTAX;
						 }
						 return rc;
					 }
				 }
			 }
			  /* Link the node to the tree */
			 pNode->pLeft = apNode[iLeft];
			 apNode[iLeft] = 0;
			 pNode->pRight = 0; /* Paranoid */
		 }
	 }
	  /* Handle post/pre icrement/decrement [i.e: ++/--] operators with precedence 3 */
	 iLeft = -1;
	 for( iCur = 0 ; iCur < nToken ; ++iCur ){
		 if( apNode[iCur] == 0 ){
			 continue;
		 }
		 pNode = apNode[iCur];
		 if( pNode->pOp && pNode->pOp->iPrec == 3 && pNode->pLeft == 0
		  && iLeft >= 0 && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS)
		  && pNode->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
		  && (pNode->pStart[-1].nType & PH7_TK_RPAREN) ){
			 /* `($b)++`: a group is no variable, and php's parser names the
			  * operator right after it -- wanting the dereference that could make
			  * it one when a prefix `++`/`--` is waiting for a variable (`++ ($j)
			  * --`), else what the context wants after an expression */
			 sxi32 iBefore = iLeft - 1;
			 const char *zTail;
			 while( iBefore >= 0 && apNode[iBefore] == 0 ){
				 iBefore--;
			 }
			 if( iBefore >= 0 && apNode[iBefore]->pOp && apNode[iBefore]->pOp->iPrec == 3
			  && apNode[iBefore]->pLeft == 0 && apNode[iBefore]->pRight == 0 ){
				 zTail = "\"->\" or \"?->\" or \"[\"";
			 }else{
				 zTail = ExprNoNodeTail(pGen,pNode->pStart,1);
			 }
			 rc = PH7_GenSyntaxError(pGen,pNode->pStart,zTail);
			 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		 }
		 if( pNode->pOp && pNode->pOp->iPrec == 3 && pNode->pLeft == 0 && iLeft >= 0
		  && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0
		  && apNode[iLeft]->pOp && apNode[iLeft]->pOp->iOp == EXPR_OP_FUNC_CALL && apNode[iLeft]->pLeft
		  && (apNode[iLeft]->pLeft->pStart->nType & PH7_TK_KEYWORD)
		  && ( SX_PTR_TO_INT(apNode[iLeft]->pLeft->pStart->pUserData) == PH7_TKWRD_ISSET
		    || SX_PTR_TO_INT(apNode[iLeft]->pLeft->pStart->pUserData) == PH7_TKWRD_EMPTY
		    || SX_PTR_TO_INT(apNode[iLeft]->pLeft->pStart->pUserData) == PH7_TKWRD_EXIT
		    || SX_PTR_TO_INT(apNode[iLeft]->pLeft->pStart->pUserData) == PH7_TKWRD_DIE
		    || SX_PTR_TO_INT(apNode[iLeft]->pLeft->pStart->pUserData) == PH7_TKWRD_EVAL ) ){
			 /* `isset($b) ++`: a construct's call is a whole expression to php's
			  * grammar, never a variable, and the step after it is the token it
			  * refuses -- wanting what follows an expression */
			 rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprNoNodeTail(pGen,pNode->pStart,1));
			 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		 }
		 if( pNode->pOp && pNode->pOp->iPrec == 3 && pNode->pLeft == 0){
			 if( iLeft >= 0 && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0
				 && ((apNode[iLeft]->pOp && apNode[iLeft]->pOp->iPrec == 2 /* Postfix */
					 /* …but `A::K++` is php's parse error, not an increment of
					  * class-level storage: a class CONSTANT is not a variable. */
					 && !PH7_ExprNodeIsClassConst(apNode[iLeft]))
				 || apNode[iLeft]->xCode == PH7_CompileVariable) ){
					 /* Link the node to the tree */
					 pNode->pLeft = apNode[iLeft];
					 apNode[iLeft] = 0;
			 }
		  }
		 iLeft = iCur;
	  }
	 iLeft = -1;
	 for( iCur = nToken -  1 ; iCur >= 0 ; iCur-- ){
		 if( apNode[iCur] == 0 ){
			 continue;
		 }
		 pNode = apNode[iCur];
		 if( pNode->pOp && pNode->pOp->iPrec == 3 && pNode->pLeft == 0){
			 if( iLeft < 0 || (apNode[iLeft]->iFlags & EXPR_NODE_PARENS)
				 || (apNode[iLeft]->pOp == 0 && apNode[iLeft]->xCode != PH7_CompileVariable)
				 || ( apNode[iLeft]->pOp && (apNode[iLeft]->pOp->iPrec != 2 /* Postfix */
					 || PH7_ExprNodeIsClassConst(apNode[iLeft]))) ){
					 {
						 /* `--A--`, `--A-- + 1`: a step right after a name a prefix one
						  * wants as its variable is that variable going on, and php
						  * names it with what would have continued it */
						 sxi32 iOperand = iCur - 1;
						 while( iOperand >= 0 && apNode[iOperand] == 0 ){
							 iOperand--;
						 }
						 if( iOperand >= 0 && pNode->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
						  && (pNode->pStart[-1].nType & PH7_TK_OP) == 0
						  && ExprPrefixStepWantsMember(pGen,apNode[iOperand]) ){
							 rc = PH7_GenSyntaxError(pGen,pNode->pStart,"\"->\" or \"?->\" or \"[\"");
							 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						 }
					 }
					 /* Not a variable. Nothing to the right at all means the operator
					  * was POSTFIX and its target (already passed over) was refused,
					  * which is where php stops; otherwise this is a PREFIX operator
					  * over a non-variable and php stops past that operand. A for()
					  * clause's comma to the right (`1 ++, $j--`) is nothing there. */
					 if( iLeft >= 0 && apNode[iLeft]->pOp && apNode[iLeft]->pOp->iOp == EXPR_OP_COMMA
					  && apNode[iLeft]->pLeft == 0 && apNode[iLeft]->pRight == 0 ){
						 iLeft = -1;
					 }
					 if( iLeft < 0 ){
						 sxi32 iBefore = iCur - 1;
						 while( iBefore >= 0 && apNode[iBefore] == 0 ){
							 iBefore--;
						 }
						 if( iBefore < 0 || (apNode[iBefore]->pOp && apNode[iBefore]->pLeft == 0
						  && apNode[iBefore]->pRight == 0
						  && (apNode[iBefore]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0) ){
							 /* Nothing on either side (`++;`, `f(--)`), or an operator before it
							  * (`$a = ++;`): a prefix operator still owed its variable, and php
							  * names the token past it -- unless that operator is a `++`/`--`
							  * itself (`[-- ++]`), whose variable this one can never open */
							 if( iBefore >= 0 && apNode[iBefore]->pOp
							  && (apNode[iBefore]->pOp->iOp == EXPR_OP_INCR || apNode[iBefore]->pOp->iOp == EXPR_OP_DECR) ){
								 rc = PH7_GenSyntaxError(pGen,pNode->pStart,0);
								 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
							 }
							 rc = ExprAdjacentTermsBefore(pGen,apNode,iCur);   /* `$i++ $j, --` */
							 if( rc != SXRET_OK ){
								 return rc;
							 }
							 rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,pNode->pEnd),0);
							 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						 }
						 return ExprWriteTargetNotAVariable(pGen,pNode);
					 }
					 if( apNode[iLeft]->pOp
					  && (apNode[iLeft]->pOp->iOp == EXPR_OP_INCR || apNode[iLeft]->pOp->iOp == EXPR_OP_DECR)
					  && apNode[iLeft]->pLeft && (apNode[iLeft]->pLeft->iFlags & EXPR_NODE_PARENS) == 0 ){
						 /* `++ $j --`: the operand is a postfix one over a variable, and
						  * php has read the whole `++$j` -- the postfix operator is what
						  * it cannot go on with, named with what the context wants after
						  * an expression (`f(++$j--)`: the `)`) */
						 rc = PH7_GenSyntaxError(pGen,apNode[iLeft]->pStart,(apNode[iLeft]->iFlags & EXPR_NODE_PRE_INCR)
							 ? 0   /* (`++ ++ $a`: a prefix step over a prefix step, named where it stands) */
							 : ExprNoNodeTail(pGen,apNode[iLeft]->pStart,1));
						 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					 }
					 {
						 /* `$i ++ ++ 3`: right after a postfix step this one is a step of
						  * its own over an increment's result, php's error at it, wanting
						  * what follows a whole expression */
						 sxi32 iBefore = iCur - 1;
						 while( iBefore >= 0 && apNode[iBefore] == 0 ){
							 iBefore--;
						 }
						 if( iBefore >= 0 && apNode[iBefore]->pOp && apNode[iBefore]->pLeft
						  && (apNode[iBefore]->pOp->iOp == EXPR_OP_INCR || apNode[iBefore]->pOp->iOp == EXPR_OP_DECR) ){
							 rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprNoNodeTail(pGen,pNode->pStart,1));
							 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						 }
					 }
					 return PH7_ExprOperandNotAVariable(pGen,apNode[iLeft]);
			 }
			 /* Link the node to the tree */
			 pNode->pLeft = apNode[iLeft];
			 apNode[iLeft] = 0;
			 /* Mark as pre-increment/decrement node */
			 pNode->iFlags |= EXPR_NODE_PRE_INCR;
		  }
		 iLeft = iCur;
	 }
	 /* Link `instanceof` BEFORE the unary(prec 4) pass. PHP gives instanceof a
	  * HIGHER precedence than logical NOT, so `!$x instanceof C` parses as
	  * `!($x instanceof C)`. instanceof lives in the generic binary pass (prec
	  * 7-16) which runs AFTER unary — leaving it there lets `!` capture $x first
	  * and yields the wrong `(!$x) instanceof C`. Collapse each `$obj instanceof
	  * Class` into a term here (left = object expr, right = class-name term) so a
	  * preceding `!` then operates on the whole subtree. The generic pass below
	  * skips it (pLeft != 0).
	  *
	  * `!` is the ONLY prefix operator below instanceof, though: php ranks `~`,
	  * the casts, `@` and unary `-`/`+` above it, so `(object)1 instanceof C` is
	  * `((object)1) instanceof C`. Those bind to the left operand first. */
	 iLeft = -1;
	 for( iCur = 0 ; iCur < nToken ; ++iCur ){
		 if( apNode[iCur] == 0 ){
			 continue;
		 }
		 pNode = apNode[iCur];
		 if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_INSTOF && pNode->pLeft == 0 ){
			 iRight = iCur + 1;
			 while( iRight < nToken && apNode[iRight] == 0 ){
				 iRight++;
			 }
			 if( iRight >= nToken || iLeft < 0 || !NODE_ISTERM(iRight) || !NODE_ISTERM(iLeft) ){
				 rc = PH7_GenSyntaxError(pGen,0,0);
				 if( rc != SXERR_ABORT ){
					 rc = SXERR_SYNTAX;
				 }
				 return rc;
			 }
			 for(;;){
				 sxi32 iPre = iLeft - 1;
				 ph7_expr_node *pPre;
				 while( iPre >= 0 && apNode[iPre] == 0 ){
					 iPre--;
				 }
				 pPre = iPre >= 0 ? apNode[iPre] : 0;
				 if( pPre == 0 || pPre->pOp == 0 || pPre->pOp->iPrec != 4 || pPre->pLeft
				  || pPre->pOp->iOp == EXPR_OP_LOGNOT ){
					 break;
				 }
				 pPre->pLeft = apNode[iLeft];
				 apNode[iLeft] = 0;
				 iLeft = iPre;
			 }
			 pNode->pLeft = apNode[iLeft];
			 pNode->pRight = apNode[iRight];
			 apNode[iLeft] = apNode[iRight] = 0;
		 }
		 iLeft = iCur;
	 }
	 /* Handle right associative unary and cast operators [i.e: !,(string),~...]  with precedence 4*/
	  iLeft = 0;
	  for( iCur = nToken -  1 ; iCur >= 0 ; iCur-- ){
		  if( apNode[iCur] ){
			  pNode = apNode[iCur];
			  if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_CLONE && pNode->pLeft == 0 ){
				  /* a clone the prefix pass left for its unary operand: everything to
				   * its right is linked by now */
				  if( iLeft > 0 && NODE_ISTERM(iLeft) ){
					  pNode->pLeft = apNode[iLeft];
					  apNode[iLeft] = 0;
					  pNode->pRight = 0;
				  }else{
					  rc = PH7_GenSyntaxError(pGen,iLeft > 0 ? apNode[iLeft]->pStart
						  : PH7_ExprTokenInStream(pGen,&pNode->pStart[1]),0);
					  return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				  }
			  }
			  if( pNode->pOp && pNode->pOp->iPrec == 4 && pNode->pLeft == 0){
				  if( iLeft > 0 ){
					  /* Link the node to the tree */
					  pNode->pLeft = apNode[iLeft];
					  apNode[iLeft] = 0;
					  if( pNode->pLeft && pNode->pLeft->pOp && pNode->pLeft->pOp->iPrec > 4 ){
						  /* "Is the operand a finished subtree?" — a binary node fills
						   * pLeft+pRight and a full ternary fills all three, but a SHORT
						   * ternary (`a ?: b`, which is what `!($a ?: $b)` hands here)
						   * fills pCond+pRight and leaves pLeft NULL on purpose. Reading
						   * pLeft alone called it unfinished and refused source php
						   * compiles — every unary and cast over a parenthesised elvis. */
						  if( pNode->pLeft->pRight == 0
							  || (pNode->pLeft->pLeft == 0 && pNode->pLeft->pCond == 0) ){
							   /* Syntax error */
							  rc = PH7_GenSyntaxError(pGen,0,0);
							  if( rc != SXERR_ABORT ){
								  rc = SXERR_SYNTAX;
							  }
							  return rc;
						  }
					  }
				  }else{
					  /* No operand. php reads left to right: a prefix operator
					   * right after a finished term (`f(int)` is `f` then the
					   * `(int)` cast) is the stray token itself; otherwise the
					   * operator wants an operand and the token after it is named. */
					  sxi32 iPrev = iCur - 1;
					  SyToken *pAfter;
					  while( iPrev >= 0 && apNode[iPrev] == 0 ){
						  iPrev--;
					  }
					  if( iPrev >= 0 && NODE_ISTERM(iPrev) ){
						  rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprStrayCloser(pGen));
					  }else{
						  pAfter = PH7_ExprTokenInStream(pGen,&pNode->pStart[1]);
						  rc = PH7_GenSyntaxError(pGen,pAfter && pAfter < pGen->pEnd ? pAfter : 0,0);
					  }
					  if( rc != SXERR_ABORT ){
						  rc = SXERR_SYNTAX;
					  }
					  return rc;
				  }
			  }
			  /* Save terminal position */
			  iLeft = iCur;
		  }
	  }
	 /* Process right-associative binary operators at precedence 5 (**):
	  * PHP's exponentiation is right-associative (2**3**2 == 512) and binds
	  * tighter than *. Walk right-to-left so the rightmost ** collapses first,
	  * yielding a right-leaning tree. */
	 for( iCur = nToken - 1 ; iCur >= 0 ; --iCur ){
		 if( apNode[iCur] == 0 ){
			 continue;
		 }
		 pNode = apNode[iCur];
		 if( pNode->pOp && pNode->pOp->iPrec == 5 && pNode->pLeft == 0 ){
			 sxi32 iL, iR;
			 /* Find the right operand */
			 iR = -1;
			 {
				 sxi32 j;
				 for( j = iCur + 1 ; j < nToken ; ++j ){
					 if( apNode[j] ){ iR = j; break; }
				 }
			 }
			 /* Find the left operand */
			 iL = -1;
			 {
				 sxi32 j;
				 for( j = iCur - 1 ; j >= 0 ; --j ){
					 if( apNode[j] ){ iL = j; break; }
				 }
			 }
			 if( iR < 0 && iL >= 0 && NODE_ISTERM(iL) ){
				 return ExprRightOperandMissing(pGen,apNode,iCur,pNode);
			 }
			 if( iR < 0 || iL < 0 || !NODE_ISTERM(iR) || !NODE_ISTERM(iL) ){
				 rc = PH7_GenSyntaxError(pGen,0,0);
				 if( rc != SXERR_ABORT ){
					 rc = SXERR_SYNTAX;
				 }
				 return rc;
			 }
			 pNode->pLeft  = apNode[iL];
			 pNode->pRight = apNode[iR];
			 apNode[iL] = 0;
			 apNode[iR] = 0;
			 /* PHP compat: ** binds tighter than unary -,+,~,!,(cast),@.
			  * The unary phase already attached its operand (pLeft) before
			  * we ran, so `-X ** Y` currently looks like (-X) ** Y. Push
			  * the ** beneath the deepest unary so we get -(X ** Y). For
			  * chains (e.g. `- -2 ** 2`), preserve the original unary order
			  * — the outermost unary stays outermost. The error-suppression
			  * operator '@' is treated identically to the other unaries:
			  * PHP also parses `**` as tighter than `@`, so `@-2 ** 2` must
			  * become `@(-(2 ** 2))`, with `@` simply passing through. Stop
			  * the walk at parenthesised sub-trees so explicitly isolated
			  * operands are respected. */
			 if( pNode->pLeft && pNode->pLeft->pOp
				 && pNode->pLeft->pOp->iPrec == 4
				 && pNode->pLeft->pLeft != 0
				 && (pNode->pLeft->iFlags & EXPR_NODE_PARENS) == 0 ){
				 ph7_expr_node *pHead = pNode->pLeft;
				 ph7_expr_node *pTail = pHead;
				 /* Walk down to the innermost hoistable unary — the one
				  * whose pLeft is a term or a parenthesised subtree. */
				 while( pTail->pLeft
					 && pTail->pLeft->pOp
					 && pTail->pLeft->pOp->iPrec == 4
					 && pTail->pLeft->pLeft != 0
					 && (pTail->pLeft->iFlags & EXPR_NODE_PARENS) == 0 ){
					 pTail = pTail->pLeft;
				 }
				 /* Splice pNode (**) between pTail and its former operand. */
				 pNode->pLeft = pTail->pLeft;
				 pTail->pLeft = pNode;
				 apNode[iCur] = pHead;
			 }
		 }
	 }
	 /* Process left and non-associative binary operators [i.e: *,/,&&,||...]*/
	 for( iPass = 0 ; iPass < (sxi32)SX_ARRAYSIZE(aBinPass) ; iPass++ ){
		 bPipePass = aBinPass[iPass] < 0;
		 i = bPipePass ? -aBinPass[iPass] : aBinPass[iPass];
		 iLeft = -1;
		 for( iCur = 0 ; iCur < nToken ; ++iCur ){
			 if( apNode[iCur] == 0 ){
				 continue;
			 }
			 pNode = apNode[iCur];
			 if( pNode->pOp && pNode->pOp->iPrec == i && pNode->pLeft == 0
			  && (i != 9 || (pNode->pOp->iOp == EXPR_OP_PIPE) == bPipePass)
			  && pNode->pOp->iOp != EXPR_OP_NULLC /* its own pass, below */ ){
				 ph7_expr_node *pRefUn = 0;      /* `=&` under a prefix unary */
				 ph7_expr_node *pRefUnOuter = 0;
				 ph7_expr_node *pRefCmp = 0;     /* binary chain to re-hang a `=&` under */
				 ph7_expr_node *pRefCmpHost = 0; /* ...the node of it whose right operand it takes */
				 ph7_expr_node *pRefSrcHost = 0; /* binary chain a `=&` SOURCE was folded into */
				 ph7_expr_node *pRefSrcParent = 0;
				 /* Get the right node */
				 iRight = iCur + 1;
				 while( iRight < nToken && apNode[iRight] == 0 ){
					 iRight++;
				 }
				 if( (iRight >= nToken || (apNode[iRight]->pOp == 0 && (apNode[iRight]->pStart->nType & PH7_TK_COLON)))
				  && iLeft >= 0 && NODE_ISTERM(iLeft) ){
					 return ExprRightOperandMissing(pGen,apNode,iCur,pNode);
				 }
				 if( iRight >= nToken || iLeft < 0 || !NODE_ISTERM(iRight) || !NODE_ISTERM(iLeft) ){
					 /* Syntax error */
					 rc = PH7_GenSyntaxError(pGen,0,0);
					 if( rc != SXERR_ABORT ){
						 rc = SXERR_SYNTAX;
					 }
					 return rc;
				 }
				 if( (i == 10 || i == 11) && apNode[iLeft]->pOp
				  && apNode[iLeft]->pOp->iPrec == i && apNode[iLeft]->pRight != 0
				  && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0 ){
					 /* php's comparison groups are NON-associative: `1 == 1 == 1` and
					  * `1 < 2 > 1` stop at the second operator (parenthesize one). */
					 rc = PH7_GenSyntaxError(pGen,pNode->pStart,0);
					 if( rc != SXERR_ABORT ){
						 rc = SXERR_SYNTAX;
					 }
					 return rc;
				 }
				 if( pNode->pOp->iOp == EXPR_OP_REF ){
					 sxi32  iTmp;
					 /* php gives `=&` ASSIGNMENT precedence -- looser than every
					  * comparison -- so `null === $x =& $a[$k]` is
					  * `null === ($x =& $a[$k])`. This table processes `=&` at 12, one
					  * step TIGHTER than `===` at 11, because the operator's own rules
					  * (the refusals below, the unary hoist, the nullsafe screens) live
					  * in this pass and moving it to 18 would leave all of them behind.
					  * A comparison has therefore already taken the variable this bind
					  * means, and the bind was left with `(null === $x)` as its target --
					  * not a variable, so the file was a parse error. symfony/translation
					  * writes exactly this shape, and it cost the whole file.
					  *
					  * Take the comparison's RIGHT operand as the bind target and hang
					  * the finished bind back under it, which is the tree php builds.
					  * Parenthesised groups are left alone: `($a === $b) =& $c` really is
					  * a refusal. */
					 /* Every binary operator this table folds before the bind takes
					  * the same way (`$a & $s =& $b`, `$a + $b * $s =& $c`): php's
					  * assignment is a whole operand there, so the bind's target is
					  * the RIGHTMOST operand of the chain to its left. */
					 if( iLeft >= 0 && apNode[iLeft] && ExprRefHostOperator(apNode[iLeft]) ){
						 pRefCmp = apNode[iLeft];
						 pRefCmpHost = pRefCmp;
						 while( ExprRefHostOperator(pRefCmpHost->pRight) ){
							 pRefCmpHost = pRefCmpHost->pRight;
						 }
						 apNode[iLeft] = pRefCmpHost->pRight;
					 }
					 /* Reference operator [i.e: '&=' ]*/
					 /* A prefix unary covers the whole BIND too — `@$a[0] =& $x` is
					  * `@($a[0] =& $x)`, and so are its `-`/`+`/`!`/`~`/cast spellings,
					  * every one of which php runs. Same hoist the assignment path makes
					  * below, re-wrapped after the operands are swapped and linked. */
					 {
						 ph7_expr_node *pUn = apNode[iLeft];
						 while( pUn->pOp && pUn->pLeft
							 && (pUn->iFlags & EXPR_NODE_PARENS) == 0
							 && (pUn->pOp->iPrec == 4 /* -, +, !, ~, @, (cast) */
							  || pUn->pOp->iOp == EXPR_OP_CLONE) ){
							 pRefUn = pUn;      /* innermost unary over the bind target */
							 pUn = pUn->pLeft;
						 }
						 if( pRefUn ){
							 pRefUnOuter = apNode[iLeft]; /* the chain's result node */
							 apNode[iLeft] = pUn;
						 }
					 }
					 /* PHP 8.0: a reference and a nullsafe chain do not mix, and php
					  * has a different sentence for each SIDE — the bind target is a
					  * write like any other, while the SOURCE gets a wording of its
					  * own. Both operands are still in written order here; the swap
					  * below turns them over. */
					 if( PH7_ExprContainsNullsafe(apNode[iLeft])
					  || PH7_ExprContainsNullsafe(apNode[iRight]) ){
						 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,
							 PH7_ExprContainsNullsafe(apNode[iLeft])
								 ? "Can't use nullsafe operator in write context"
								 : "Cannot take reference of a nullsafe chain");
						 if( rc != SXERR_ABORT ){
							 rc = SXERR_SYNTAX;
						 }
						 return rc;
					 }
					 /* A member LHS (`$o->p =& $x`, `self::$s =& $x`) is a valid
					  * reference target — PH7_ExprIsModifiableValue accepts
					  * EXPR_OP_ARROW (`->`) and a static-PROPERTY `::`, and rejects
					  * both a class CONSTANT and the nullsafe `?->` form, so no extra
					  * PH7_OP_MEMBER guard is needed here. The runtime member
					  * ref-store is emitted by the STORE_REF codegen below. */
					 if( (apNode[iLeft]->xCode == PH7_CompileShortArray || apNode[iLeft]->xCode == PH7_CompileShortList)
					  && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0 ){
						 /* `[ $c ] =& $arr`: a `[...]` destructuring is a target php's `=`
						  * takes, and the `&` after it is what no list assignment has
						  * (as for `list($c) =& $arr`) */
						 rc = PH7_GenCompileError(pGen,E_PARSE,pNode->pStart->nLine,"syntax error, unexpected token \"&\"");
						 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					 }
					 if( PH7_ExprIsModifiableValue(apNode[iLeft]) == FALSE ){
						 /* The bind TARGET is not a variable: php stops at the `=`. */
						 return ExprWriteTargetNotAVariable(pGen,pNode);
					 }
					 /* (a SUBSCRIPT target is no exception: `$a[0] =& $x + $z =& $w` is
					  * `($a[0] =& $x) + ($z =& $w)`, and `$a[0] =& new A` is php's
					  * refusal, exactly as for a plain variable) */
					 {
						 if( PH7_ExprIsModifiableValue(apNode[iRight]) == FALSE && pRefUn == 0 ){
							 /* The source php binds is a `variable`, so the bind ends
							  * where the variable does: `$r =& $a + 1` is
							  * `($r =& $a) + 1`. Every binary operator tighter than
							  * this pass has already taken that variable as its left
							  * operand; take the leftmost one back as the source and
							  * hang the finished bind in its place. */
							 ph7_expr_node *pP = apNode[iRight];
							 while( ExprIsUngroupedBinary(pP) && ExprIsUngroupedBinary(pP->pLeft)
							  && PH7_ExprIsModifiableValue(pP->pLeft) == FALSE ){
								 pP = pP->pLeft;
							 }
							 if( ExprIsUngroupedBinary(pP) && (pP->pLeft->iFlags & EXPR_NODE_PARENS) == 0
							  && PH7_ExprIsModifiableValue(pP->pLeft) ){
								 pRefSrcHost = apNode[iRight];
								 pRefSrcParent = pP;
								 apNode[iRight] = pP->pLeft;
							 }
						 }
						 if(  PH7_ExprIsModifiableValue(apNode[iRight]) == FALSE ){
							 ph7_expr_node *pNewSrc;
							 /* The SOURCE has to be a variable too, and php's `&new` /
							  * `&clone` legacy productions each stop somewhere of their
							  * own: `$r =& clone $o` names the `clone` keyword (nothing
							  * in a `variable` may start with it), while `$r =& new A`
							  * enters php 4's `&new` rule, which wants the ARGUMENT
							  * list — `expecting "("` — unless one was written, in
							  * which case the rule completes and php asks for the
							  * dereference like everything else. PHL accepted BOTH
							  * spellings and silently bound a copy. */
							 if( apNode[iRight]->pOp
								 && apNode[iRight]->pOp->iOp == EXPR_OP_CLONE ){
								 rc = PH7_GenSyntaxError(pGen,apNode[iRight]->pStart,0);
								 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
							 }
							 pNewSrc = apNode[iRight];
							 while( ExprIsUngroupedBinary(pNewSrc) ){
								 pNewSrc = pNewSrc->pLeft;   /* `$r =& new A(1) + 1` */
							 }
							 if( pNewSrc->pOp && pNewSrc->pOp->iOp == EXPR_OP_NEW ){
								 /* (a class in parentheses is no argument list,
								  * `new (f())`; an anonymous class is a whole
								  * `new` and wants the dereference, `new class {}`) */
								 const ph7_expr_node *pClass = pNewSrc->pLeft;
								 int bArgs = pClass && ( pClass->xCode == PH7_CompileAnnonClass
									 || ( pClass->pOp && pClass->pOp->iOp == EXPR_OP_FUNC_CALL
									   && (pClass->iFlags & EXPR_NODE_PARENS) == 0 ) );
								 SyToken *pNMin = 0, *pNMax = 0;
								 PH7_ExprSubtreeSpan(pNewSrc,&pNMin,&pNMax);
								 rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,pNMax),
									 bArgs ? "\"->\" or \"?->\" or \"[\"" : "\"(\"");
								 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
							 }
							 return PH7_ExprOperandNotAVariable(pGen,apNode[iRight]);
						 }
					 }
					 /* Swap operands */
					 iTmp = iRight;
					 iRight = iLeft;
					 iLeft = iTmp;
				 }
				 /* Link the node to the tree */
				 pNode->pLeft = apNode[iLeft];
				 pNode->pRight = apNode[iRight];
				 apNode[iLeft] = apNode[iRight] = 0;
				 if( pRefUn ){
					 /* Re-wrap: the unary chain now covers the whole bind. */
					 pRefUn->pLeft = pNode;
					 apNode[iCur] = pRefUnOuter;
				 }
				 if( pRefSrcHost ){
					 /* Re-hang: the bind takes its source's place in the chain. */
					 pRefSrcParent->pLeft = pNode;
					 apNode[iCur] = pRefSrcHost;
				 }
				 if( pRefCmp ){
					 /* Re-hang: the chain now operates on the bind's value. */
					 pRefCmpHost->pRight = apNode[iCur] ? apNode[iCur] : pNode;
					 apNode[iCur] = pRefCmp;
				 }
			 }
			 iLeft = iCur;
		 }
	 }
	 /* `??`: php's own level, LOOSER than `||` and tighter than `?:`, and
	  * right-associative -- `$a ?? $b ?? $c` is `$a ?? ($b ?? $c)`, so the
	  * middle operand is read in the inner `??`'s isset-context, and
	  * `$a ?? $b || $c` is `$a ?? ($b || $c)`. It shares precedence 16 with
	  * `||` in the table and used to be folded left to right with it. */
	 iRight = -1;
	 for( iCur = nToken - 1 ; iCur >= 0 ; iCur-- ){
		 if( apNode[iCur] == 0 ){
			 continue;
		 }
		 pNode = apNode[iCur];
		 if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_NULLC && pNode->pLeft == 0 ){
			 iLeft = iCur - 1;
			 while( iLeft >= 0 && apNode[iLeft] == 0 ){
				 iLeft--;
			 }
			 if( iRight < 0 && iLeft >= 0 && NODE_ISTERM(iLeft) ){
				 return ExprRightOperandMissing(pGen,apNode,iCur,pNode);
			 }
			 if( iLeft < 0 || iRight < 0 || !NODE_ISTERM(iRight) || !NODE_ISTERM(iLeft) ){
				 rc = PH7_GenSyntaxError(pGen,0,0);
				 if( rc != SXERR_ABORT ){
					 rc = SXERR_SYNTAX;
				 }
				 return rc;
			 }
			 pNode->pLeft = apNode[iLeft];
			 pNode->pRight = apNode[iRight];
			 apNode[iLeft] = apNode[iRight] = 0;
		 }
		 iRight = iCur;
	 }
	 /* Handle the ternary operator. (expr1) ? (expr2) : (expr3)
	  * Note that we do not need a precedence loop here since
	  * we are dealing with a single operator.
	  */
	  iLeft = -1;
	  for( iCur = 0 ; iCur < nToken ; ++iCur ){
		  if( apNode[iCur] == 0 ){
			  continue;
		  }
		  pNode = apNode[iCur];
		  /* `pLeft == 0` alone does NOT mean "not linked yet" for this operator: a
		   * SHORT ternary (`a ?: b`) leaves pLeft NULL on purpose and records its
		   * operands in pCond/pRight. A completed elvis node sitting in this slot —
		   * which is what a parenthesised group leaves behind, `($a ?: $b)` — was
		   * therefore re-entered here, and the term to its left is whatever the
		   * enclosing expression put there (the `=` of `$x = ($a ?: $b);`), so the
		   * "missing condition" branch fired on source php compiles. pCond is the
		   * real linked/not-linked marker, and the nesting scan below already
		   * reads it that way. */
		  if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_QUESTY && pNode->pLeft == 0
			  && pNode->pCond == 0 ){
			  sxi32 iNest = 1;
			  SyToken *pColonPast = 0; /* the token past the `:` (an elvis clears its slot) */
			  if( iLeft < 0 || !NODE_ISTERM(iLeft) ){
				  /* Missing condition */
				  rc = PH7_GenSyntaxError(pGen,pNode->pStart,0);
				  if( rc != SXERR_ABORT ){
					  rc = SXERR_SYNTAX;
				  }
				  return rc;
			  }
			  /* Get the right node */
			  iRight = iCur + 1;
			  while( iRight < nToken  ){
				  if( apNode[iRight] ){
					  if( apNode[iRight]->pOp && apNode[iRight]->pOp->iOp == EXPR_OP_QUESTY && apNode[iRight]->pCond == 0){
						  /* Increment nesting level */
						  ++iNest;
					  }else if( apNode[iRight]->pStart->nType & PH7_TK_COLON /*:*/ ){
						  /* Decrement nesting level */
						  --iNest;
						  if( iNest <= 0 ){
							  break;
						  }
					  }
				  }
				  iRight++;
			  }
			  if( iRight > iCur + 1 ){
				  /* Recurse and process the then expression. php still wants its `:`
				   * or an operator there, too many tokens to list: a stray token in
				   * it carries no "expecting" tail, whatever closes the statement. */
				  const char *zSaveCloser = pGen->zClauseCloser;
				  int nSaveCommaOk = pGen->nCommaExprOk;
				  pGen->zClauseCloser = 0;
				  pGen->nCommaExprOk = 0;
				  rc = ExprMakeTree(&(*pGen),&apNode[iCur + 1],iRight - iCur - 1);
				  pGen->zClauseCloser = zSaveCloser;
				  pGen->nCommaExprOk = nSaveCommaOk;
				  if( rc != SXRET_OK ){
					  return rc;
				  }
				  /* Link the node to the tree */
				  pNode->pLeft = apNode[iCur + 1];
			  }else{
				  /* Elvis operator (?:): pLeft stays NULL.
				   * NODE_ISTERM() recognizes this node as complete via pCond. */
			  }
			  if( iRight >= nToken ){
				  /* No `:` at all, and the then expression is complete: php stops on
				   * the token past it (the statement's `;`, a group's `)`, an
				   * argument's `,`) where it wanted the `:`. */
				  SyToken *pPast = iCur + 1 < nToken ? ExprSubtreePastToken(apNode[iCur + 1])
					  : pNode->pEnd; /* nothing after the `?` */
				  rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,pPast),0);
				  if( rc != SXERR_ABORT ){
					  rc = SXERR_SYNTAX;
				  }
				  return rc;
			  }
			  pColonPast = apNode[iRight] ? apNode[iRight]->pEnd : 0;
			  apNode[iCur + 1] = 0;
			  if( iRight + 1 < nToken ){
				  /* Recurse and process the else expression */
				  rc = ExprMakeTree(&(*pGen),&apNode[iRight + 1],nToken - iRight - 1);
				  if( rc != SXRET_OK ){
					  return rc;
				  }
				  /* Link the node to the tree */
				  pNode->pRight = apNode[iRight + 1];
				  apNode[iRight + 1] =  apNode[iRight] = 0;
				  if( pNode->pRight && pNode->pRight->pOp && pNode->pRight->pOp->iOp == EXPR_OP_QUESTY
				   && (pNode->pRight->iFlags & EXPR_NODE_PARENS) == 0
				   && !(pNode->pLeft == 0 && pNode->pRight->pLeft == 0) ){
					  /* php's ternary is left-associative, and since 8.0 it refuses
					   * to guess: `a ? b : c ? d : e` (its `(a ? b : c) ? d : e`, this
					   * tree's `a ? b : (c ? d : e)`) is a compile error. Only a run of
					   * `?:` alone is harmless: either grouping gives the same value. */
					  const char *zShape = pNode->pLeft == 0
						  ? "Unparenthesized `a ?: b ? c : d` is not supported. Use either `(a ?: b) ? c : d` or `a ?: (b ? c : d)`"
						  : (pNode->pRight->pLeft == 0
							  ? "Unparenthesized `a ? b : c ?: d` is not supported. Use either `(a ? b : c) ?: d` or `a ? b : (c ?: d)`"
							  : "Unparenthesized `a ? b : c ? d : e` is not supported. Use either `(a ? b : c) ? d : e` or `a ? b : (c ? d : e)`");
					  rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,"%s",zShape);
					  if( rc == SXERR_ABORT ){
						  return SXERR_ABORT;
					  }
				  }
			  }else{
				  /* A `:` with no else expression: php's parse error on the token
				   * past the `:`. */
				  rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,pColonPast),0);
				  if( rc != SXERR_ABORT ){
					 rc = SXERR_SYNTAX;
				 }
				 return rc;
			  }
			  /* Point to the condition */
			  pNode->pCond  = apNode[iLeft];
			  apNode[iLeft] = 0;
			  break;
		  }
		  iLeft = iCur;
	  }
	 /* Process right associative binary operators [i.e: '=','+=','/=']
	  * Note: All right associative binary operators have precedence 18
	  * so there is no need for a precedence loop here.
	  */
	 iRight = -1;
	 for( iCur = nToken -  1 ; iCur >= 0 ; iCur--){
		 if( apNode[iCur] == 0 ){
			 continue;
		 }
		 pNode = apNode[iCur];
		 if( pNode->pOp && pNode->pOp->iPrec == 18 && pNode->pLeft == 0 ){
			 /* Get the left node */
			 iLeft = iCur - 1;
			 while( iLeft >= 0 && apNode[iLeft] == 0 ){
				 iLeft--;
			 }
			 if( iRight < 0 && iLeft >= 0 && NODE_ISTERM(iLeft) ){
				 const ph7_expr_node *pTarget = apNode[iLeft];
				 /* (php's grammar gives the assignment the operand right before it:
				  * `$a + $b =` is `$a + ($b = ...`, still owed its value) */
				 while( !ExprNodeHasVariableShape(pTarget) && pTarget->pOp
				  && (pTarget->iFlags & EXPR_NODE_PARENS) == 0   /* (a group is whole: `( $c ?: $d ) =`) */
				  && pTarget->pOp->iOp != EXPR_OP_INSTOF ){   /* (its right is a class reference) */
					 if( pTarget->pRight ){
						 pTarget = pTarget->pRight;
					 }else if( pTarget->pLeft
					  && ( pTarget->pOp->iOp == EXPR_OP_UMINUS || pTarget->pOp->iOp == EXPR_OP_UPLUS
					    || pTarget->pOp->iOp == EXPR_OP_LOGNOT || pTarget->pOp->iOp == EXPR_OP_BITNOT
					    || pTarget->pOp->iOp == EXPR_OP_TYPECAST || pTarget->pOp->iOp == EXPR_OP_ALT ) ){
						 pTarget = pTarget->pLeft;   /* a prefix operator's operand (`-$a ** $b =`) */
					 }else{
						 break;
					 }
				 }
				 if( !ExprNodeHasVariableShape(pTarget) ){
					 /* `1 = ;`, `match (1) { ... } =`: php stops on the operator */
					 sxi32 rcV = PH7_GenSyntaxError(pGen,pNode->pStart,ExprNoNodeTail(pGen,pNode->pStart,1));
					 return rcV == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				 }
				 return ExprRightOperandMissing(pGen,apNode,iCur,pNode);
			 }
			 if( iLeft < 0 || iRight < 0 || !NODE_ISTERM(iRight) || !NODE_ISTERM(iLeft) ){
				 /* Syntax error */
				 if( pNode->pOp->iOp == EXPR_OP_NULLC_ASSIGN ){
					 /* PHP-compatible parse error for a malformed null coalescing assignment */
					 rc = PH7_GenCompileError(pGen,E_PARSE,pNode->pStart->nLine,
						 "syntax error, unexpected token \"%z\"",&pNode->pOp->sOp);
				 }else{
					 rc = PH7_GenSyntaxError(pGen,0,0);
				 }
				 if( rc != SXERR_ABORT ){
					 rc = SXERR_SYNTAX;
				 }
				 return rc;
			 }
			 if( apNode[iLeft]->pOp && apNode[iLeft]->pOp->iOp == EXPR_OP_FUNC_CALL
			  && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0 && !ExprNodeHasVariableShape(apNode[iLeft]) ){
				 /* `isset ( $a ) = 1`: a construct's result is a whole expression
				  * before the operator comes up, and php names the operator */
				 rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprNoNodeTail(pGen,pNode->pStart,1));
				 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			 }
			 /* PHP 8.0: reject any nullsafe link in an assignment LHS,
			  * including deeper chains like $a?->b->c = 1 and
			  * $a?->b[0] = 1 where the outer op is '->' or '[' but the
			  * chain still contains a `?->` that cannot participate in
			  * a write.
			  *
			  * The ACCESS CHAIN only. php binds `A op $lv = B` as `A op ($lv = B)`,
			  * so in `$o?->m() !== null && $x = 1` the target is `$x` and the
			  * nullsafe belongs to a comparison that is merely READ -- a walk of the
			  * whole left operand refused that shape, which aws-sdk-php writes and so
			  * does anything that tests a nullsafe call and captures a value in one
			  * condition. When the left operand is such a NEIGHBOUR the spine walk
			  * below settles the target and asks the same question of it. */
			 if( ExprChainHasNullsafe(apNode[iLeft])
			  /* (a CALL target is asked about first: `$a?->b() = 1` is php's
			   * "Can't use method return value", GenStateWriteTargetCheck's) */
			  && !(apNode[iLeft]->pOp && apNode[iLeft]->pOp->iOp == EXPR_OP_FUNC_CALL) ){
				 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,
					 "Can't use nullsafe operator in write context");
				 if( rc != SXERR_ABORT ){
					 rc = SXERR_SYNTAX;
				 }
				 return rc;
			 }
			 /* Every PREFIX unary in php covers the whole assignment rather than just
			  * its target: `@$x = expr` is `@($x = expr)`, and so are `-$x = 5`,
			  * `+$x = 5`, `!$x = 5`, `~$x = 5`, `(int)$x = 5` and `clone $o = 5` —
			  * every one of them RUNS in php, writing $x and then applying the
			  * operator to the result. The unary phase has already bound the operator
			  * to the LHS, which leaves the assignment staring at a non-lvalue, so
			  * walk down to the innermost operand, let the assignment bind THERE, and
			  * re-wrap below. Only `@` was handled here, so the other eight spellings
			  * did not compile at all. A PARENTHESISED operand (`(-$x) = 5`) is a
			  * genuine non-lvalue and stays refused, and `new` keeps its own
			  * production, where php refuses too.
			  * Same shape as the '**'-beneath-unary hoist further up. */
			 pSuppress = 0;
			 pUnOuter = 0;
			 {
				 ph7_expr_node *pUn = apNode[iLeft];
				 while( pUn->pOp && pUn->pLeft
					 && (pUn->iFlags & EXPR_NODE_PARENS) == 0
					 && (pUn->pOp->iPrec == 4 /* -, +, !, ~, @, (cast) */
					  || pUn->pOp->iOp == EXPR_OP_CLONE) ){
					 pSuppress = pUn;  /* innermost unary seen so far */
					 pUn = pUn->pLeft;
				 }
				 if( pSuppress ){
					 pUnOuter = apNode[iLeft]; /* the chain's result node */
					 apNode[iLeft] = pUn;
				 }
			 }
			 if( PH7_ExprIsModifiableValue(apNode[iLeft]) == FALSE ){
				 /* php binds `A op $lv = B` as `A op ($lv = B)`: assignment takes the
				  * immediate lvalue on its left, not the whole binary subtree. When the
				  * left operand is a (non-lvalue) binary/comparison/logical subtree, walk
				  * its right spine down to the deepest modifiable lvalue and reparent the
				  * assignment there, leaving the binary operator as the outer node.
				  * Covers the very common `while (false !== $p = strpos(...))` idiom.
				  * A PARENTHESISED subtree is one operand to php (`($a + $b) = 1`,
				  * `($a ?: $b) = 1`, `$a + ($b) = 1`): no spine runs through it. */
				 if( pSuppress == 0 && apNode[iLeft]->pOp && apNode[iLeft]->pRight
				  && (apNode[iLeft]->iFlags & EXPR_NODE_PARENS) == 0
				  && apNode[iLeft]->pOp->iOp != EXPR_OP_DC /* `C::{$p} = 1`: a fetch, no host */ ){
					 ph7_expr_node *pHost = apNode[iLeft];
					 ph7_expr_node *pParent = pHost;
					 while( pParent->pRight && pParent->pRight->pOp && pParent->pRight->pRight
						 && (pParent->pRight->iFlags & EXPR_NODE_PARENS) == 0
						 && ExprIsAccessChainRoot(pParent->pRight) == FALSE
						 && PH7_ExprIsModifiableValue(pParent->pRight) == FALSE ){
						 pParent = pParent->pRight;
					 }
					 if( pParent->pRight && (pParent->pRight->iFlags & EXPR_NODE_PARENS) ){
						 return ExprWriteTargetNotAVariable(pGen,pNode);
					 }
					 if( pParent->pOp && pParent->pOp->iOp == EXPR_OP_INSTOF ){
						 /* `$a instanceof $g = 1`: a class reference is no target, and
						  * php's parser stops on the operator after it */
						 return ExprWriteTargetNotAVariable(pGen,pNode);
					 }
					 /* The spine ends on the target php would take. A `?->` in ITS chain
					  * is the write refusal the head of this function makes for a target
					  * standing alone -- `$q && $a?->b = 1` is `$q && ($a?->b = 1)`. */
					 if( ExprChainHasNullsafe(pParent->pRight)
					  && pParent->pRight->pOp && pParent->pRight->pOp->iOp == EXPR_OP_FUNC_CALL ){
						 /* ...asked about the call first, as php does (`$q && $a?->b() = 1`) */
						 const ph7_expr_node *pCallee = pParent->pRight->pLeft;
						 int bMethod = pCallee && pCallee->pOp
							 && ( pCallee->pOp->iOp == EXPR_OP_ARROW || pCallee->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
							   || pCallee->pOp->iOp == EXPR_OP_DC )
							 && (pCallee->iFlags & EXPR_NODE_PARENS) == 0;
						 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,bMethod
							 ? "Can't use method return value in write context"
							 : "Can't use function return value in write context");
						 return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					 }
					 if( ExprChainHasNullsafe(pParent->pRight) ){
						 rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,
							 "Can't use nullsafe operator in write context");
						 if( rc != SXERR_ABORT ){
							 rc = SXERR_SYNTAX;
						 }
						 return rc;
					 }
					 /* The spine may end on a PREFIX unary rather than on the lvalue
					  * itself -- `c && !$d = f()`, which php reads as
					  * `c && !($d = f())` exactly as it reads the unparenthesised
					  * `!$d = f()`. Walk that chain down the same way the top-level
					  * hoist above does and let the assignment bind at its innermost
					  * operand, leaving the unary wrapped around the assignment. The
					  * spine walk stopped at the unary (a unary node has no pRight),
					  * so the whole shape was `syntax error, unexpected token "="`. */
					 if( pParent->pRight && PH7_ExprIsModifiableValue(pParent->pRight) == FALSE ){
						 ph7_expr_node *pUn = pParent->pRight;
						 ph7_expr_node *pInnerUn = 0;
						 while( pUn->pOp && pUn->pLeft
							 && (pUn->iFlags & EXPR_NODE_PARENS) == 0
							 && (pUn->pOp->iPrec == 4 /* -, +, !, ~, @, (cast) */
							  || pUn->pOp->iOp == EXPR_OP_CLONE) ){
							 pInnerUn = pUn;
							 pUn = pUn->pLeft;
						 }
						 if( pInnerUn
							 && ( PH7_ExprIsModifiableValue(pUn)
							   || ( pNode->pOp->iVmOp == PH7_OP_STORE && pUn->pOp == 0
							     && (pUn->iFlags & EXPR_NODE_PARENS) == 0
							     && (pUn->xCode == PH7_CompileList || pUn->xCode == PH7_CompileShortList) ) )
							 && PH7_ExprContainsNullsafe(pUn) == 0 ){
							 pNode->pLeft = apNode[iRight]; /* assignment RHS value */
							 pNode->pRight = pUn;           /* the extracted lvalue */
							 pInnerUn->pLeft = pNode;       /* the unary chain now covers it */
							 apNode[iCur] = pHost;
							 apNode[iLeft] = apNode[iRight] = 0;
							 iRight = iCur;
							 continue;
						 }
					 }
					 if( pParent->pRight
						 && ( PH7_ExprIsModifiableValue(pParent->pRight)
						   /* ...or a destructuring pattern, for a plain `=`: `false !== [$a, $b]
						    * = f()` is `false !== ([$a, $b] = f())` */
						   || ( pNode->pOp->iVmOp == PH7_OP_STORE && pParent->pRight->pOp == 0
						     && (pParent->pRight->iFlags & EXPR_NODE_PARENS) == 0
						     && ( pParent->pRight->xCode == PH7_CompileList
						       || pParent->pRight->xCode == PH7_CompileShortList ) ) )
						 && PH7_ExprContainsNullsafe(pParent->pRight) == 0 ){
						 pNode->pLeft = apNode[iRight];   /* assignment RHS value */
						 pNode->pRight = pParent->pRight; /* the extracted lvalue */
						 pParent->pRight = pNode;         /* assignment becomes the op's right child */
						 apNode[iCur] = pHost;            /* the binary subtree root is the result */
						 apNode[iLeft] = apNode[iRight] = 0;
						 iRight = iCur;
						 continue;
					 }
				 }
				 if( pNode->pOp->iVmOp != PH7_OP_STORE ||
					 (apNode[iLeft]->xCode != PH7_CompileList && apNode[iLeft]->xCode != PH7_CompileShortList) ){
					 /* The target is not a `variable` in php's grammar: php stops at
					  * the assignment operator itself, whatever the target was. */
					 return ExprWriteTargetNotAVariable(pGen,pNode);
				 }
			 }
			 /* Link the node to the tree (Reverse) */
			 pNode->pLeft = apNode[iRight];
			 pNode->pRight = apNode[iLeft];
			 apNode[iLeft] = apNode[iRight] = 0;
			 if( pSuppress ){
				 /* Re-wrap: the unary chain now covers the whole assignment. */
				 pSuppress->pLeft = pNode;
				 apNode[iCur] = pUnOuter;
			 }
		 }
		 iRight = iCur;
	 }
	 /* Process left associative binary operators that have the lowest precedence [i.e: and,or,xor] */
	 for( i = 19 ; i < 23 ; i++ ){
		 iLeft = -1;
		 for( iCur = 0 ; iCur < nToken ; ++iCur ){
			 if( apNode[iCur] == 0 ){
				 continue;
			 }
			 pNode = apNode[iCur];
			 if( pNode->pOp && pNode->pOp->iPrec == i && pNode->pLeft == 0 ){
				 /* Get the right node */
				 iRight = iCur + 1;
				 while( iRight < nToken && apNode[iRight] == 0 ){
					 iRight++;
				 }
				 if( iRight >= nToken && iLeft >= 0 && NODE_ISTERM(iLeft) ){
					 /* ...but two operands side by side before it (`$i++ $j ,` in a
					  * for clause) are php's error first, reading left to right */
					 rc = ExprAdjacentTermsBefore(pGen,apNode,iCur);
					 if( rc != SXRET_OK ){
						 return rc;
					 }
					 return ExprRightOperandMissing(pGen,apNode,iCur,pNode);
				 }
				 if( iRight >= nToken || iLeft < 0 || !NODE_ISTERM(iRight) || !NODE_ISTERM(iLeft) ){
					 /* Syntax error */
					 rc = PH7_GenSyntaxError(pGen,0,0);
					 if( rc != SXERR_ABORT ){
						 rc = SXERR_SYNTAX;
					 }
					 return rc;
				 }
				 /* Link the node to the tree */
				 pNode->pLeft = apNode[iLeft];
				 pNode->pRight = apNode[iRight];
				 apNode[iLeft] = apNode[iRight] = 0;
			 }
			 iLeft = iCur;
		 }
	 }
	 /* Point to the root of the expression tree */
	 for( iCur = 1 ; iCur < nToken ; ++iCur ){
		 if( apNode[iCur] ){
			 if( (apNode[iCur]->pOp || apNode[iCur]->xCode ) && apNode[0] != 0){
				 /* Name the START of the stray subtree (`$i<3` -> `$i`), not the
				  * operator sitting at its slot. */
				 SyToken *pBadTok = ExprSubtreeFirstToken(apNode[iCur]);
				 rc = PH7_GenSyntaxError(pGen,pBadTok ? pBadTok : apNode[iCur]->pStart,
					 ExprStrayCloser(pGen));
				  if( rc != SXERR_ABORT ){
					  rc = SXERR_SYNTAX;
				  }
				  return rc;
			 }
			 apNode[0] = apNode[iCur];
			 apNode[iCur] = 0;
		 }
	 }
	 return SXRET_OK;
 }
 /*
  * Build an expression tree from the freshly extracted raw tokens.
  * If successful, the root of the tree is stored in ppRoot.
  * When errors,PH7 take care of generating the appropriate error message.
  * This is the public interface used by the most code generator routines.
  */
/* Is pTok `->` or `?->`? */
static int ExprTokIsObjectOp(const SyToken *pTok)
{
	return (pTok->nType & PH7_TK_OP)
		&& ( (pTok->sData.nByte == 2 && SyMemcmp(pTok->sData.zString,"->",2) == 0)
		  || (pTok->sData.nByte == 3 && SyMemcmp(pTok->sData.zString,"?->",3) == 0) );
}
/*
 * php's class_name_reference after `instanceof`: a class name (`A`, `\A\B`,
 * `static`), a variable reached with no call (`$c`, `$o->p`, `$a[0]`, `A::$p`)
 * or a parenthesized expression. Anything else is its parse error at the first
 * token it refuses -- a literal, `[`, `-`, `new`, the `(` of a call, the name
 * of a `::` that reaches no variable (wanting one). Answers that token, with
 * *pzWant, or 0. pTok is the token after the operator.
 */
static SyToken * ExprInstanceofRefuses(ph7_gen_state *pGen,SyToken *pTok,const char **pzWant)
{
	SyToken *pEnd = pGen->pEnd,*p = pTok,*pClose;
	int bName = 0;   /* the reference is a class NAME so far: only a `::` goes on */
	*pzWant = 0;
	if( p >= pEnd ){
		return 0;   /* nothing (the tree's to name) */
	}
	if( p->nType & PH7_TK_LPAREN ){
		/* `( expr )`, which nothing dereferences: `instanceof (A)->b` is php's
		 * error at the `->` */
		PH7_DelimitNestedTokens(&p[1],pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
		p = pClose < pEnd ? &pClose[1] : pEnd;
		if( p < pEnd && ( (p->nType & PH7_TK_OSB) || ExprTokIsObjectOp(p) ) ){
			return p;
		}
		return 0;
	}
	if( p->nType & PH7_TK_FQNAME ){
		p++;
		bName = 1;
	}else if( (p->nType & PH7_TK_NSSEP) || ((p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && (p->nType & PH7_TK_OP) == 0) ){
		bName = 1;
		if( (p->nType & PH7_TK_NSSEP) == 0 && PH7_ReservedWordKind(p) != PH7_RSV_NONE
		 && PH7_ReservedWordKind(p) != PH7_RSV_STATIC
		 && !(&p[1] < pEnd && (p[1].nType & PH7_TK_NSSEP) && GenStateTokensGlued(p,&p[1])) ){
			return p;   /* a reserved word names no class (`namespace\A` is a name) */
		}
		while( p < pEnd && ((p->nType & PH7_TK_NSSEP) || ((p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && (p->nType & PH7_TK_OP) == 0)) ){
			p++;
			if( p < pEnd && (p->nType & PH7_TK_NSSEP) == 0 && (p[-1].nType & PH7_TK_NSSEP) == 0 ){
				break;
			}
		}
	}else if( p->nType & PH7_TK_DOLLAR ){
		while( p < pEnd && (p->nType & PH7_TK_DOLLAR) ){
			p++;
		}
		if( p < pEnd && (p->nType & PH7_TK_OCB) ){
			PH7_DelimitNestedTokens(&p[1],pEnd,PH7_TK_OCB,PH7_TK_CCB,&pClose);
			p = pClose < pEnd ? &pClose[1] : pEnd;
		}else if( p < pEnd ){
			p++;
		}
	}else{
		return p;
	}
	while( p < pEnd ){
		if( bName && ( (p->nType & PH7_TK_OSB) || ExprTokIsObjectOp(p) ) ){
			return p;   /* `instanceof A->b`, `instanceof A[0]`: a name is no variable */
		}
		if( p->nType & PH7_TK_OSB ){
			PH7_DelimitNestedTokens(&p[1],pEnd,PH7_TK_OSB,PH7_TK_CSB,&pClose);
			p = pClose < pEnd ? &pClose[1] : pEnd;
		}else if( (p->nType & PH7_TK_OP) && p->sData.nByte >= 2
		 && ( (p->sData.nByte == 2 && SyMemcmp(p->sData.zString,"->",2) == 0)
		   || (p->sData.nByte == 3 && SyMemcmp(p->sData.zString,"?->",3) == 0) ) ){
			p++;
			if( p < pEnd && (p->nType & PH7_TK_DOLLAR) ){
				p++;
			}
			if( p < pEnd && (p->nType & PH7_TK_OCB) ){
				PH7_DelimitNestedTokens(&p[1],pEnd,PH7_TK_OCB,PH7_TK_CCB,&pClose);
				p = pClose < pEnd ? &pClose[1] : pEnd;
			}else if( p < pEnd ){
				p++;
			}
		}else if( (p->nType & PH7_TK_OP) && p->sData.nByte == 2 && SyMemcmp(p->sData.zString,"::",2) == 0 ){
			p++;
			bName = 0;
			if( p >= pEnd || (p->nType & PH7_TK_DOLLAR) == 0 ){
				*pzWant = "variable or \"$\"";
				return p < pEnd ? p : 0;
			}
			p++;
			if( p < pEnd ){
				p++;
			}
		}else if( p->nType & PH7_TK_LPAREN ){
			return p;   /* a call: no class reference */
		}else{
			break;
		}
	}
	return 0;
}
/*
 * Whether the `::` at pDc continues the class_name_reference of a `new` with no
 * argument list yet (`new E ::`, `new $c ::`, `new E::$x ::`): php's grammar
 * reaches only a static property's variable there, and wants one.
 */
static int ExprDcInNewReference(ph7_gen_state *pGen,SyToken *pDc)
{
	SyToken *pBase,*p,*pBad;
	const char *zWant;
	sxi32 iDepth = 0;
	if( pGen->pTokenSet == 0 ){
		return FALSE;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	for( p = &pDc[-1] ; p >= pBase ; p-- ){
		if( p->nType & (PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( p->nType & (PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth-- == 0 ){
				return FALSE;
			}
		}else if( iDepth > 0 ){
			continue;
		}else if( (p->nType & PH7_TK_OP) && p->pUserData
		 && ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_NEW ){
			break;
		}else if( (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP|PH7_TK_FQNAME|PH7_TK_DOLLAR)) == 0
		 && !((p->nType & PH7_TK_OP) && p->pUserData
		   && (((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_ARROW
		    || ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_NULLSAFE_ARROW
		    || ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_DC)) ){
			return FALSE;
		}
	}
	if( p < pBase ){
		return FALSE;
	}
	pBad = ExprInstanceofRefuses(pGen,&p[1],&zWant);
	return zWant != 0 && (pBad == &pDc[1] || (pBad == 0 && &pDc[1] >= pGen->pEnd));
}
/* Whether the `::` at pDc follows the group of a `new (expr)`, which takes no
 * `::` at all: the tree refuses the operator itself (`new (E) :: 1`). */
static int ExprDcAfterNewGroup(ph7_gen_state *pGen,const SyToken *pDc)
{
	const SyToken *pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	const SyToken *pOpen = &pDc[-1];
	sxi32 iDepth = 0;
	if( pDc <= pBase || (pDc[-1].nType & PH7_TK_RPAREN) == 0 ){
		return FALSE;
	}
	for( ; pOpen >= pBase ; pOpen-- ){
		if( pOpen->nType & PH7_TK_RPAREN ){
			iDepth++;
		}else if( (pOpen->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
			return ExprFollowsNew(pGen,pOpen);
		}
	}
	return FALSE;
}
/*
 * An attribute group written inside an expression (`f(#[A] 1)`) may only open
 * a closure: `function`, `fn`, `static` and one of them, or another group
 * (the next group is keyed to the same token). Anything else is php's parse
 * error at that token. `new #[A] class` is the anonymous class's own.
 */
static sxi32 ExprAttrTargetRefused(ph7_gen_state *pGen,SyToken *pTok)
{
	SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	SyToken *pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
	sxi32 rc;
	if( pTok > pBase && pTok <= pStreamEnd && PH7_GenCloserRefused(pGen,&pTok[-1]) ){
		/* a closer php's scanner refused before the group is its error first
		 * (`$b = $c } #[A] ;`) */
		return PH7_GenUnmatchedCloser(pGen,&pTok[-1]);
	}
	if( pTok > pBase && (pTok[-1].nType & PH7_TK_KEYWORD) && (pTok[-1].nType & PH7_TK_MEMBER_NAME) == 0
	 && ( SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_ISSET || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_EMPTY
	   || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_UNSET || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_LIST
	   || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_EXIT || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_DIE
	   || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_MATCH || SX_PTR_TO_INT(pTok[-1].pUserData) == PH7_TKWRD_EVAL ) ){
		/* `isset #[A] (`: the construct wants its `(` there; `exit` its operand */
		ph7_trivia *pGroup = PH7_GenAttrKeyedGroup(pGen,pTok);
		sxu32 nKw = (sxu32)SX_PTR_TO_INT(pTok[-1].pUserData);
		const char *zExitTail = (nKw == PH7_TKWRD_EXIT || nKw == PH7_TKWRD_DIE)
			? ExprNoNodeTail(pGen,pTok,1) : 0;   /* (a bare exit is an operand whole: `f(exit #[A])`) */
		rc = PH7_GenCompileError(pGen,E_PARSE,pGroup ? pGroup->nLine : pTok[-1].nLine,
			"syntax error, unexpected token \"#[\"%s%s",
			(nKw == PH7_TKWRD_EXIT || nKw == PH7_TKWRD_DIE) ? (zExitTail ? ", expecting " : "") : ", expecting \"(\"",
			zExitTail ? zExitTail : "");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pTok > pBase && ( ((pTok[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&pTok[-1]))
	   || PH7_ReservedWordKind(&pTok[-1]) == PH7_RSV_STATIC ) ){
		/* `$o::#[A] C`: after `::` the group is a stray token itself; after a bare
		 * `static` (`static #[A] ::`, `static #[A] fn`) php wanted the `::` -- a
		 * static closure's groups come before its `static` */
		ph7_trivia *pGroup = PH7_GenAttrKeyedGroup(pGen,pTok);
		int bStatic = PH7_ReservedWordKind(&pTok[-1]) == PH7_RSV_STATIC;
		rc = PH7_GenCompileError(pGen,E_PARSE,pGroup ? pGroup->nLine : pTok[-1].nLine,
			"syntax error, unexpected token \"#[\"%s",bStatic ? ", expecting \"::\"" : "");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( &pTok[-1] > pBase && GenStateIsReadonly(&pTok[-1]) && (pTok[-2].nType & PH7_TK_OP)
	 && pTok[-2].pUserData && ((const ph7_expr_op *)pTok[-2].pUserData)->iOp == EXPR_OP_NEW ){
		/* `new readonly #[A] class`: the groups come before the modifier, so php
		 * wanted the `class` where this one stands */
		ph7_trivia *pGroup = PH7_GenAttrKeyedGroup(pGen,pTok);
		rc = PH7_GenCompileError(pGen,E_PARSE,pGroup ? pGroup->nLine : pTok[-1].nLine,
			"syntax error, unexpected token \"#[\", expecting \"class\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pTok > pBase && (pTok[-1].nType & PH7_TK_OP) && pTok[-1].pUserData
	 && ( ((const ph7_expr_op *)pTok[-1].pUserData)->iOp == EXPR_OP_NEW
	   || ((const ph7_expr_op *)pTok[-1].pUserData)->iOp == EXPR_OP_INSTOF
	   || ((const ph7_expr_op *)pTok[-1].pUserData)->iOp == EXPR_OP_REF
	   || ( (((const ph7_expr_op *)pTok[-1].pUserData)->iOp == EXPR_OP_INCR
	      || ((const ph7_expr_op *)pTok[-1].pUserData)->iOp == EXPR_OP_DECR) && !ExprTokenIsPostfixStep(pGen,&pTok[-1]) )
	   || ( (pTok[-1].nType & PH7_TK_AMPER) && &pTok[-1] > pBase && (pTok[-2].nType & PH7_TK_EQUAL) ) ) ){
		/* No closure is the operand of these: after `new` php wanted the
		 * anonymous `class` there (and names the token); after `++`, `=&` and
		 * `instanceof` the group is a stray token itself */
		ph7_trivia *pGroup;
		if( ((const ph7_expr_op *)pTok[-1].pUserData)->iOp == EXPR_OP_NEW ){
			if( (pTok->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pTok->pUserData) == PH7_TKWRD_CLASS ){
				return SXRET_OK;
			}
			/* the anonymous class's modifier stands between its groups and `class`,
			 * which php wants right after it */
			if( GenStateIsReadonly(pTok) ){
				if( &pTok[1] < pStreamEnd
				 && (pTok[1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pTok[1].pUserData) == PH7_TKWRD_CLASS ){
					return SXRET_OK;
				}
				rc = PH7_GenSyntaxError(pGen,&pTok[1] < pStreamEnd ? &pTok[1] : 0,"\"class\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			rc = PH7_GenSyntaxError(pGen,pTok < pStreamEnd ? pTok : 0,"\"class\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		pGroup = PH7_GenAttrKeyedGroup(pGen,pTok);
		rc = PH7_GenCompileError(pGen,E_PARSE,pGroup ? pGroup->nLine : pTok[-1].nLine,"syntax error, unexpected token \"#[\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pTok > pBase && (ExprTokenEndsOperand(&pTok[-1]) || ExprTokenIsPostfixStep(pGen,&pTok[-1])) ){
		/* `$x = 1 #[A];`, `f(1 #[A])`: right after an operand the group is a stray
		 * token itself, named with what the context wants after an operand */
		ph7_trivia *pGroup = PH7_GenAttrKeyedGroup(pGen,pTok);
		const char *zTail = ExprNoNodeTail(pGen,pTok,1);
		if( pTok[-1].nType & PH7_TK_RPAREN ){
			/* (a `list(...)` is a target only: its `=` was wanted there) */
			const SyToken *pOpen;
			sxi32 iDepth = 0;
			for( pOpen = &pTok[-1] ; pOpen > pBase ; pOpen-- ){
				if( pOpen->nType & PH7_TK_RPAREN ){
					iDepth++;
				}else if( (pOpen->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
					break;
				}
			}
			if( iDepth == 0 && pOpen > pBase && (pOpen[-1].nType & PH7_TK_KEYWORD)
			 && SX_PTR_TO_INT(pOpen[-1].pUserData) == PH7_TKWRD_LIST ){
				zTail = "\"=\"";
			}
		}
		rc = PH7_GenCompileError(pGen,E_PARSE,pGroup ? pGroup->nLine : pTok[-1].nLine,
			"syntax error, unexpected token \"#[\"%s%s",zTail ? ", expecting " : "",zTail ? zTail : "");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	switch( PH7_ReservedWordKind(pTok) ){
	case PH7_RSV_FUNC:
		return SXRET_OK;
	case PH7_RSV_STATIC:
		if( &pTok[1] < pStreamEnd && PH7_ReservedWordKind(&pTok[1]) == PH7_RSV_FUNC ){
			return SXRET_OK;
		}
		rc = PH7_GenSyntaxError(pGen,&pTok[1] < pStreamEnd ? &pTok[1] : 0,"\"function\" or \"fn\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	default:
		break;
	}
	if( (pTok->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pTok->pUserData) == PH7_TKWRD_CLASS
	 && pTok > pBase && ExprFollowsNew(pGen,pTok) ){
		return SXRET_OK;
	}
	rc = PH7_GenSyntaxError(pGen,pTok < pStreamEnd ? pTok : 0,"\"function\" or \"fn\" or \"static\" or \"#[\"");
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * Whether pOpen is the `(` of a group holding nothing (`( )`): one no operand
 * comes before (a call's), nor a construct whose `(` may stand empty (`array()`,
 * `function ()`, `exit()`). isset() and empty() take no empty list either.
 */
PH7_PRIVATE int PH7_ExprEmptyGroupAt(ph7_gen_state *pGen,const SyToken *pOpen)
{
	const SyToken *pBase = (const SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( (pOpen->nType & PH7_TK_LPAREN) == 0 || (pOpen[1].nType & PH7_TK_RPAREN) == 0 ){
		return 0;
	}
	if( pOpen <= pBase ){
		return 1;
	}
	if( (pOpen[-1].nType & PH7_TK_KEYWORD) && (pOpen[-1].nType & PH7_TK_OP) == 0 ){
		return ExprParenWantsOperand(&pOpen[-1]);
	}
	return !ExprTokenEndsOperand(&pOpen[-1]) && (pOpen[-1].nType & PH7_TK_AMPER) == 0;
}
/* ExprNoNodeTail for the compilers: the tail for a token no expression takes,
 * with or without an operand ended right before it. */
PH7_PRIVATE const char * PH7_ExprStrayTokenTail(ph7_gen_state *pGen,SyToken *pTok,int bAfterOperand)
{
	return ExprNoNodeTail(pGen,pTok,bAfterOperand);
}
/* Is the innermost bracket open at pTok (searched back to pFloor) a subscript's
 * `[` -- one written after an operand? An array literal is a term of its own,
 * whose commas never come this way. */
static int ExprCommaInSubscript(ph7_gen_state *pGen,const SyToken *pTok,const SyToken *pFloor)
{
	const SyToken *p;
	sxi32 iDepth = 0;
	for( p = &pTok[-1] ; p >= pFloor ; p-- ){
		if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth-- == 0 ){
				return (p->nType & PH7_TK_OSB) && p > (const SyToken *)SySetBasePtr(pGen->pTokenSet)
					&& ExprTokenEndsOperand(&p[-1]);
			}
		}
	}
	return 0;
}
/* Does pTok stand at the expression's own level -- no bracket opened since
 * pFloor, its first token, is still open? */
static int ExprAtTopLevel(ph7_gen_state *pGen,const SyToken *pTok,const SyToken *pFloor)
{
	const SyToken *p;
	sxi32 iDepth = 0;
	(void)pGen;
	for( p = &pTok[-1] ; p >= pFloor ; p-- ){
		if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth-- == 0 ){
				return 0;
			}
		}
	}
	return 1;
}
/* php's refusal of a token no expression takes where collecting stopped: named,
 * wanting what the construct around it wanted there (ExprNoNodeTail). */
static sxi32 ExprStrayToken(ph7_gen_state *pGen,SyToken *pTok,int iLastWasTerm)
{
	sxi32 rc = PH7_GenSyntaxError(&(*pGen),pTok,ExprNoNodeTail(pGen,pTok,iLastWasTerm));
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * A comma read while the innermost bracket collected so far is a GROUPING paren
 * (one no callee stands before) or a braced member name: php's parser names it
 * there. What stands
 * before it in the group is built first -- on a copy, the tree's own passes
 * relink the nodes -- so an error in it is the one reported. Answers SXRET_OK
 * when the comma is no group's.
 */
static sxi32 ExprGroupCommaRefused(ph7_gen_state *pGen,SySet *pExprNode,SyToken *pComma)
{
	ph7_expr_node **apSeen = (ph7_expr_node **)SySetBasePtr(pExprNode);
	ph7_expr_node *apCopy[64];
	sxi32 n = (sxi32)SySetUsed(pExprNode);
	sxi32 i,iDepth = 0,iOpen = -1;
	sxi32 rc;
	for( i = n - 1 ; i >= 0 ; i-- ){
		const ph7_expr_node *pNode = apSeen[i];
		if( pNode->xCode == PH7_CompileShortArray || pNode->xCode == PH7_CompileShortList ){
			continue;
		}
		if( pNode->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth++;
		}else if( pNode->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( iDepth-- == 0 ){
				iOpen = i;
				break;
			}
		}
	}
	if( iOpen < 0 || (apSeen[iOpen]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OCB)) == 0
	 || n - iOpen - 1 > (sxi32)SX_ARRAYSIZE(apCopy) ){
		return SXRET_OK;
	}
	/* (a braced member name, `$a->{b, 1}` -- the only `{` collected here -- holds
	 * one expression, as a group does) */
	if( (apSeen[iOpen]->pStart->nType & PH7_TK_LPAREN)
	 && apSeen[iOpen]->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && (apSeen[iOpen]->pStart[-1].nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(&apSeen[iOpen]->pStart[-1]) ){
		/* `$d :: ( E , 1 )`: no member's name opens on the `(`, which php names
		 * before it reads into it */
		rc = PH7_GenSyntaxError(&(*pGen),apSeen[iOpen]->pStart,
			apSeen[iOpen]->pStart[-1].sData.zString[0] == ':' ? 0 : "identifier or variable or \"{\" or \"$\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( iOpen == 0 && (apSeen[0]->pStart->nType & PH7_TK_LPAREN) && apSeen[0]->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet) ){
		/* the slice opens on the `(`: a statement's own word before it, outside the
		 * slice, may make it a call's (`exit(1, 2);`) */
		const SyToken *pWord = &apSeen[0]->pStart[-1];
		if( PH7_ReservedWordKind(pWord) == PH7_RSV_OPERAND
		 || ( pWord->sData.nByte == sizeof("clone")-1
		   && SyStrnicmp(pWord->sData.zString,"clone",sizeof("clone")-1) == 0 ) ){
			return SXRET_OK;
		}
	}
	if( iOpen > 0 && (apSeen[iOpen]->pStart->nType & PH7_TK_LPAREN) ){
		/* a callee before the `(` makes it a call's: a term, a closer, or one of the
		 * words php reads as a call (`clone(`, `exit(`) */
		const ph7_expr_node *pBefore = apSeen[iOpen - 1];
		if( (pBefore->pOp == 0 && pBefore->xCode) || (pBefore->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB))
		 || ((pBefore->pStart->nType & PH7_TK_KEYWORD) && PH7_ReservedWordKind(pBefore->pStart) != PH7_RSV_PREFIX
		     && SX_PTR_TO_INT(pBefore->pStart->pUserData) != PH7_TKWRD_NEW)
		 || PH7_ReservedWordKind(pBefore->pStart) == PH7_RSV_OPERAND   /* `exit(`, `die(` */
		 || ( pBefore->pStart->sData.nByte == sizeof("clone")-1
		   && SyStrnicmp(pBefore->pStart->sData.zString,"clone",sizeof("clone")-1) == 0 ) ){
			return SXRET_OK;
		}
	}
	{
		/* (a `( )` holding nothing before it is php's error first: `( ) $a . ( string , )`) */
		SyToken *pEmpty = PH7_GenEmptyGroupBefore(pGen,pComma);
		if( pEmpty ){
			rc = PH7_GenSyntaxError(pGen,pEmpty,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( iOpen > 0 ){
		/* (a stray `:` before the group is php's error first: `$f = : ( $a , $b )`) */
		sxi32 iColon = ExprStrayColonBefore(&(*pGen),apSeen,iOpen);
		if( iColon >= 0 ){
			SyToken *pColon = apSeen[iColon]->pStart;
			rc = PH7_GenSyntaxError(pGen,pColon,ExprNoNodeTail(pGen,pColon,
				pColon > (SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprTokenEndsOperand(&pColon[-1])));
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	rc = SXRET_OK;
	if( n - iOpen - 1 > 0 ){
		const char *zSaveCloser = pGen->zClauseCloser;
		int nSaveCommaOk = pGen->nCommaExprOk;
		SyMemcpy((const void *)&apSeen[iOpen + 1],(void *)apCopy,(sxu32)(n - iOpen - 1) * sizeof(ph7_expr_node *));
		pGen->zClauseCloser = 0;
		pGen->nCommaExprOk = 0;
		rc = ExprVerifyNodes(&(*pGen),apCopy,n - iOpen - 1);
		if( rc == SXRET_OK ){
			rc = ExprMakeTree(&(*pGen),apCopy,n - iOpen - 1);
		}
		pGen->zClauseCloser = zSaveCloser;
		pGen->nCommaExprOk = nSaveCommaOk;
	}
	if( rc == SXRET_OK ){
		rc = PH7_GenSyntaxError(&(*pGen),pComma,0);
	}
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
PH7_PRIVATE sxi32 PH7_ExprMakeTree(ph7_gen_state *pGen,SySet *pExprNode,ph7_expr_node **ppRoot)
{
	ph7_expr_node *aStack[EXPR_STACK_NODES];
	ph7_expr_node **apNode;
	ph7_expr_node *pNode;
	SyToken *pStray = 0;   /* a token no expression takes, where collecting stopped */
	int iStrayTerm = 0;    /* ...and whether an operand ended right before it */
	int bStrayWord = 0;    /* ...a reserved word, which its extraction refuses */
	SyToken *pSaveEnd = 0;
	sxu32 nNode;
	sxi32 rc;
	/* Reset node container */
	SySetReset(pExprNode);
	pNode = 0; /* Prevent compiler warning */
	/* Extract nodes one after one until we hit the end of the input */
	{
		int iLastWasTerm = 0;
		int bAfterMemberOp = 0; /* TRUE iff the previous node was -> / ?-> / :: */
		ph7_expr_node *pPrev = 0;
		while( pGen->pIn < pGen->pEnd ){
			if( SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,pGen->pIn)
			 && !( SySetUsed(pExprNode) == 0   /* (an expression OPENING on a closure owns its groups) */
			    && ( PH7_ReservedWordKind(pGen->pIn) == PH7_RSV_FUNC
			      || ( PH7_ReservedWordKind(pGen->pIn) == PH7_RSV_STATIC && &pGen->pIn[1] < pGen->pEnd
			        && PH7_ReservedWordKind(&pGen->pIn[1]) == PH7_RSV_FUNC ) ) ) ){
				rc = ExprAttrTargetRefused(pGen,pGen->pIn);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			if( SySetUsed(&pGen->aTrivia) > 0 && &pGen->pIn[1] < pGen->pEnd
			 && PH7_ReservedWordKind(pGen->pIn) == PH7_RSV_STATIC
			 && PH7_GenAttrKeyedTo(pGen,&pGen->pIn[1]) ){
				/* `static #[A] fn`: the static closure is read as one node, so its
				 * second token is looked at here */
				rc = ExprAttrTargetRefused(pGen,&pGen->pIn[1]);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			if( SySetUsed(&pGen->aTrivia) > 0 && &pGen->pIn[1] < pGen->pEnd
			 && GenStateIsReadonly(pGen->pIn) && PH7_GenAttrKeyedTo(pGen,&pGen->pIn[1]) ){
				/* `new readonly #[A] class`: the same for the anonymous class */
				rc = ExprAttrTargetRefused(pGen,&pGen->pIn[1]);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			if( bAfterMemberOp && pPrev && pPrev->pOp
			 && (pPrev->pOp->iOp == EXPR_OP_ARROW || pPrev->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
			   || pPrev->pOp->iOp == EXPR_OP_DC)
			 && (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_DOLLAR|PH7_TK_OCB)) == 0
			 && pPrev->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && ( ExprTokenEndsOperand(&pPrev->pStart[-1])
			   || (pPrev->pStart[-1].nType & (PH7_TK_KEYWORD|PH7_TK_DOLLAR)) )
			 && !ExprYieldFromAt(pGen,&pPrev->pStart[-1])   /* (`yield from ?->`: no object) */
			 && !(pPrev->pOp->iOp == EXPR_OP_DC && ExprDcAfterNewGroup(pGen,pPrev->pStart)) ){
				/* `$a ?-> 1 c`, `$a ?-> ( c(), $d )`: after `->`/`?->` only a member's
				 * name opens, and php's parser names the token in its place before
				 * reading on (an operator with no object before it, `f( -> , 1)`, is
				 * the error itself, named later) */
				if( pPrev->pStart[-1].nType & PH7_TK_NUM ){
					/* `2 -> 1`: a number takes no member operator, and php's parser
					 * refuses the operator itself */
					rc = PH7_GenSyntaxError(&(*pGen),pPrev->pStart,ExprNoNodeTail(pGen,pPrev->pStart,1));
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( pPrev->pOp->iOp != EXPR_OP_DC && ExprFollowsNew(pGen,&pPrev->pStart[-1]) ){
					/* ...but right after `new E`, no argument list written, php's
					 * parser refuses the `->` itself (`new E ?-> "x"`), wanting what
					 * the context does after a whole expression */
					rc = PH7_GenSyntaxError(&(*pGen),pPrev->pStart,ExprNoNodeTail(pGen,pPrev->pStart,1));
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				{
					/* ...after two operands side by side ahead of it (`b ( ) c ?-> ??`),
					 * which php's parser met first */
					ph7_expr_node **apSeen = (ph7_expr_node **)SySetBasePtr(pExprNode);
					int bInQuesty;
					sxi32 iAdj = ExprFirstAdjacentOperand(apSeen,(sxi32)SySetUsed(pExprNode),&bInQuesty);
					if( iAdj >= 0 ){
						rc = PH7_GenSyntaxError(&(*pGen),apSeen[iAdj]->pStart,bInQuesty ? 0 : ExprStrayCloser(pGen));
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,pPrev->pOp->iOp != EXPR_OP_DC
					? "identifier or variable or \"{\" or \"$\""
					/* (`::` names it bare: `Cls :: 1 sm`, but after `new E` wants the variable) */
					: ExprDcInNewReference(pGen,pPrev->pStart) ? "variable or \"$\"" : 0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( !bAfterMemberOp && (pGen->pIn->nType & (PH7_TK_OCB|PH7_TK_ARRAY_OP)) ){
				/* A body inside an expression -- a closure's, a match's, an
				 * anonymous class's -- is taken with the term it belongs to, so a
				 * `{` met here can only name a member (`$o->{$n}`, `C::{$k}`).
				 * Anywhere else (`f() {`, `($a) {`, `= {`, php 8's removed `$a{0}`
				 * offset) no expression takes it; nor a `=>`, which an array
				 * literal, a match arm, a foreach and a yield split off before
				 * their parts get here. php's parser stops on the token, before
				 * anything after it: what stands before it is judged first (`1
				 * foreach (...) {` names the `foreach`, `f($a as $k => $v)` the
				 * `as`), then the token is named (below). */
				pStray = pGen->pIn;
				iStrayTerm = iLastWasTerm;
				break;
			}
			if( pPrev && (pGen->pIn->nType & PH7_TK_COMMA)
			 && &pGen->pIn[-3] >= (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && (pGen->pIn[-1].nType & PH7_TK_COLON) && (pGen->pIn[-2].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
			 && (pGen->pIn[-3].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) && ExprInCallArguments(pGen,pGen->pIn) ){
				/* `f ( b : , 2 3 )`: a named argument with nothing after its label
				 * is php's error at the comma the moment it is read */
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pPrev && (pGen->pIn->nType & PH7_TK_COMMA)
			 && (pGen->pIn[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) && ExprInCallArguments(pGen,pGen->pIn) ){
				/* `f ( , list )`: a call's argument that is nothing is php's error at
				 * its comma the moment it is read -- wanting the list's `)` after an
				 * earlier argument -- unless that one was a label with nothing after
				 * it (`f ( a : , ,`), refused at its own comma first */
				SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
				if( (pGen->pIn[-1].nType & PH7_TK_COMMA) && &pGen->pIn[-4] >= pBase
				 && (pGen->pIn[-2].nType & PH7_TK_COLON) && (pGen->pIn[-3].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
				 && (pGen->pIn[-4].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) ){
					rc = PH7_GenSyntaxError(&(*pGen),&pGen->pIn[-1],0);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,(pGen->pIn[-1].nType & PH7_TK_COMMA) ? "\")\"" : 0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pPrev && (pGen->pIn->nType & PH7_TK_COMMA) ){
				/* `($c , ? : $d)`: a comma standing directly in a grouping paren is php's
				 * error the moment it is read -- ahead of anything a later extraction
				 * refuses -- once what stands before it in the group is sound */
				rc = ExprGroupCommaRefused(&(*pGen),pExprNode,pGen->pIn);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			if( pPrev && (pGen->pIn->nType & PH7_TK_COMMA)
			 && ExprCommaInSubscript(pGen,pGen->pIn,((ph7_expr_node **)SySetBasePtr(pExprNode))[0]->pStart) ){
				/* `$b[$a, 1]`: a subscript holds one expression, and php's parser
				 * names the comma, wanting the `]` -- once a literal before it has
				 * been read (`[ $c = ] [ 1 , 2 ]` is the `]` in the literal) */
				ph7_expr_node **apSeen = (ph7_expr_node **)SySetBasePtr(pExprNode);
				sxu32 nSeen;
				for( nSeen = 0 ; nSeen < SySetUsed(pExprNode) ; ++nSeen ){
					ph7_expr_node *pLit = apSeen[nSeen];
					if( pLit && pLit->pOp == 0 && pLit->xCode == PH7_CompileShortArray
					 && (pLit->pStart->nType & PH7_TK_OSB) && &pLit->pStart[1] < &pLit->pEnd[-1] ){
						rc = PH7_GenProbeListElements(&(*pGen),&pLit->pStart[1],&pLit->pEnd[-1],
							PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS,"\"]\"");
						if( rc != SXRET_OK ){
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
					}
				}
				/* ...and a body read before it (`$g[fn() => = $x, 1]` is the `=`) */
				rc = PH7_ExprProbeBodiesBefore(&(*pGen),apSeen,(sxi32)SySetUsed(pExprNode));
				if( rc != SXRET_OK ){
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				{
					/* ...wanting nothing when an operator before it still owes its
					 * operand (`$f[0 . ,`) */
					const SyToken *pB = &pGen->pIn[-1];
					int bOwed = (pB->nType & PH7_TK_OP) && pB->pUserData
						&& (pB->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_OSB|PH7_TK_LPAREN|PH7_TK_OCB)) == 0
						&& !ExprTokenEndsOperand(pB)
						&& !(pB->sData.nByte == 2 && (pB->sData.zString[0] == '+' || pB->sData.zString[0] == '-')
						     && pB->sData.zString[1] == pB->sData.zString[0]);
					rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,bOwed ? 0 : "\"]\"");
				}
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pGen->nCommaExprOk > 0 && pPrev == 0 && (pGen->pIn->nType & PH7_TK_COMMA) ){
				/* `for (,;;)`: a clause opening on a comma; php names it, wanting the
				 * clause's own closer */
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,ExprStrayWordTail(pGen,pGen->pIn));
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pGen->nCommaExprOk > 0 && pPrev && (pPrev->pStart->nType & PH7_TK_COMMA)
			 && (pGen->pIn->nType & PH7_TK_COMMA)
			 && ExprAtTopLevel(pGen,pGen->pIn,((ph7_expr_node **)SySetBasePtr(pExprNode))[0]->pStart) ){
				/* `$i++, , $j--` in a for clause: the second comma has nothing before
				 * it, and php's parser names it */
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( !iLastWasTerm && pPrev && pPrev->pOp && (pGen->pIn->nType & PH7_TK_COMMA)
			 && (pPrev->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB|PH7_TK_COMMA)) == 0
			 && !( (pPrev->pOp->iOp == EXPR_OP_INCR || pPrev->pOp->iOp == EXPR_OP_DECR)
			    && pPrev->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			    && ExprTokenEndsOperand(&pPrev->pStart[-1]) ) ){
				/* `$i = , 0`, `! , 1`: the operator still wants its operand, and
				 * php's parser names the comma standing there -- after `->`/`?->`
				 * wanting the member's name (`f($c->, d)`) */
				if( (pPrev->pOp->iOp == EXPR_OP_ARROW || pPrev->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
				   || pPrev->pOp->iOp == EXPR_OP_DC)
				 && pPrev->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				 && !ExprTokenEndsOperand(&pPrev->pStart[-1])
				 && (pPrev->pStart[-1].nType & (PH7_TK_KEYWORD|PH7_TK_DOLLAR)) == 0 ){
					/* ...but a member operator with no object before it (`f( :: , $d)`)
					 * is php's error itself, wanting what its position wanted */
					rc = PH7_GenSyntaxError(&(*pGen),pPrev->pStart,ExprNoNodeTail(pGen,pPrev->pStart,0));
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( (pPrev->pOp->iOp == EXPR_OP_INCR || pPrev->pOp->iOp == EXPR_OP_DECR)
				 && pPrev->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				 && (pPrev->pStart[-1].nType & PH7_TK_OP) && pPrev->pStart[-1].pUserData
				 && ( ((const ph7_expr_op *)pPrev->pStart[-1].pUserData)->iOp == EXPR_OP_INCR
				   || ((const ph7_expr_op *)pPrev->pStart[-1].pUserData)->iOp == EXPR_OP_DECR )
				 && &pPrev->pStart[-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				 && ExprTokenEndsOperand(&pPrev->pStart[-2]) ){
					/* ...but a second postfix `++` (`$i++ ++,`) is php's error itself:
					 * an increment's result is no variable */
					return ExprStrayToken(pGen,pPrev->pStart,1);
				}
				if( (pPrev->pOp->iOp == EXPR_OP_INCR || pPrev->pOp->iOp == EXPR_OP_DECR)
				 && pPrev->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				 && (pPrev->pStart[-1].nType & PH7_TK_OP) && pPrev->pStart[-1].pUserData
				 && ( ((const ph7_expr_op *)pPrev->pStart[-1].pUserData)->iOp == EXPR_OP_INCR
				   || ((const ph7_expr_op *)pPrev->pStart[-1].pUserData)->iOp == EXPR_OP_DECR ) ){
					/* ...and a `++` after a PREFIX one (`f(-- ++, 1)`) is no variable for
					 * it: php names the inner operator */
					rc = PH7_GenSyntaxError(&(*pGen),pPrev->pStart,0);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,
					(pPrev->pOp->iOp == EXPR_OP_ARROW || pPrev->pOp->iOp == EXPR_OP_NULLSAFE_ARROW)
						? "identifier or variable or \"{\" or \"$\"" : 0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( iLastWasTerm && !bAfterMemberOp && SySetUsed(pExprNode) > 0
			 && ( ( (pGen->pIn->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) && (pGen->pIn->nType & PH7_TK_OP) == 0
			     && PH7_ReservedWordKind(pGen->pIn) != PH7_RSV_NONE )
			   /* (`new` and `clone` are operator tokens here, and prefix ones) */
			   || ( (pGen->pIn->nType & PH7_TK_OP) && pGen->pIn->pUserData
			     && ( ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_NEW
			       || ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_CLONE ) ) )
			 && !(&pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_NSSEP)) ){
				/* `null public function m()`: a reserved word right after an operand
				 * is the second of two side by side -- the operator words (`and`,
				 * `instanceof`...) are operator tokens here. php's parser stops on it,
				 * before anything it would open (`function m(` read as a closure). */
				pStray = pGen->pIn;
				iStrayTerm = 1;
				break;
			}
			if( iLastWasTerm && SySetUsed(pExprNode) > 0
			 && ( (pGen->pIn->nType & PH7_TK_ELLIPSIS)
			   || ( (pGen->pIn->nType & PH7_TK_OP) && pGen->pIn->pUserData
			     && ( ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_LOGNOT
			       || ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_BITNOT
			       || ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_ALT
			       || ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_TYPECAST ) )
			   || ( (pGen->pIn->nType & (PH7_TK_LPAREN|PH7_TK_OSB)) && (pGen->pIn[-1].nType & PH7_TK_NUM) )
			   || ( (pGen->pIn[-1].nType & (PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR)) && (pGen->pIn->nType & PH7_TK_OP)
			     && pGen->pIn->pUserData
			     && ( ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_INCR
			       || ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_DECR ) )
			   || ( (pGen->pIn->nType & (PH7_TK_LPAREN|PH7_TK_OSB)) && pPrev
			     && ExprNotDereferencable(pPrev,(pGen->pIn->nType & PH7_TK_LPAREN) ? EXPR_OP_FUNC_CALL : EXPR_OP_SUBSCRIPT) )
			   || ( (pGen->pIn->nType & (PH7_TK_LPAREN|PH7_TK_OSB))
			     && pPrev && pPrev->pOp && (pPrev->pOp->iOp == EXPR_OP_INCR || pPrev->pOp->iOp == EXPR_OP_DECR) ) ) ){
				/* After an operand a `...` spreads nothing (`$a ...`), a prefix-only
				 * operator opens nothing (`$o ! &&`), and a number
				 * is no callee nor container (`2 (`, `1 [ , 2]`) nor a literal a
				 * variable to increment (`0 -- $j`), nor an increment's result a container or a
				 * callee (`$i++[0]`, `$i++(0)`), nor a closure or a match literal, a
				 * heredoc or a magic constant what php's grammar would not reach into
				 * (`function () {} (`): php's parser stops on the token */
				pStray = pGen->pIn;
				iStrayTerm = 1;
				break;
			}
			if( !bAfterMemberOp && (pGen->pIn->nType & PH7_TK_OP) && GenStateTokIsArrowOrDc(pGen->pIn)
			 && pGen->pIn > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && !ExprTokenEndsOperand(&pGen->pIn[-1])
			 && (pGen->pIn[-1].nType & (PH7_TK_DOLLAR|PH7_TK_HEREDOC|PH7_TK_NOWDOC|PH7_TK_BSTR)) == 0
			 && !( (pGen->pIn[-1].nType & (PH7_TK_KEYWORD|PH7_TK_ID))
			    && ( PH7_ReservedWordKind(&pGen->pIn[-1]) == PH7_RSV_NONE
			      || PH7_ReservedWordKind(&pGen->pIn[-1]) == PH7_RSV_STATIC
			      || ExprWordIsMemberOrVariableName(pGen,&pGen->pIn[-1]) ) ) ){   /* `$class->` */
				/* `return -> $this value`: a member operator with no object before
				 * it is php's error the moment it is read, wanting what its
				 * position wanted -- after a stray `:` before it, which php's
				 * parser stopped on first (`= : :: H`) */
				if( (pGen->pIn[-1].nType & PH7_TK_COLON) && ExprSeenColonIsStray(pExprNode,&pGen->pIn[-1]) ){
					rc = PH7_GenSyntaxError(&(*pGen),&pGen->pIn[-1],ExprNoNodeTail(&(*pGen),&pGen->pIn[-1],
						&pGen->pIn[-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprTokenEndsOperand(&pGen->pIn[-2])));
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( ExprTokenIsPostfixStep(&(*pGen),&pGen->pIn[-1]) ){
					/* after a postfix step the expression is whole (`echo $a ++ ->`,
					 * named with what follows one) -- unless the step itself had no
					 * variable to step (`A ++ ::`, `1 ++ ->`), php's error first */
					SyToken *pOp = &pGen->pIn[-1];
					SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
					int bBare = (&pOp[-1] >= pBase) && ( (pOp[-1].nType & (PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR))
						|| ( (pOp[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && (pOp[-1].nType & PH7_TK_MEMBER_NAME) == 0
						  && !(&pOp[-2] >= pBase && (pOp[-2].nType & PH7_TK_DOLLAR))
						  && !(&pOp[-2] >= pBase && GenStateTokIsArrowOrDc(&pOp[-2])) ) );
					rc = bBare ? PH7_GenSyntaxError(&(*pGen),pOp,ExprNoNodeTail(&(*pGen),pOp,1))
					           : PH7_GenSyntaxError(&(*pGen),pGen->pIn,ExprNoNodeTail(&(*pGen),pGen->pIn,1));
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,ExprNoNodeTail(&(*pGen),pGen->pIn,0));
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( (pGen->pIn->nType & PH7_TK_AMPER) && pGen->pIn > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && (pGen->pIn[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA))
			 && ExprInCallArguments(pGen,pGen->pIn) && !ExprAmpOpensReference(&(*pGen),pGen->pIn) ){
				/* `f(& ...)`, `f(& a: 1)`: an argument opening on `&` is php's
				 * error at the `&` before anything after it (call-time
				 * pass-by-reference left its grammar in 5.4) */
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,ExprArgumentTail(&(*pGen),pGen->pIn));
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( !bAfterMemberOp && !iLastWasTerm && SySetUsed(pExprNode) > 0
			 && (pGen->pIn->nType & (PH7_TK_KEYWORD|PH7_TK_ID))
			 && ExprReservedWordIsStray(&(*pGen),pGen->pIn) ){
				/* `$z : echo $x`: the `:` is php's error, before the word */
				pStray = pGen->pIn;
				bStrayWord = 1;
				break;
			}
			if( (pGen->pIn->nType & PH7_TK_OSB) && SySetUsed(pExprNode) > 0 ){
				SyToken *pClose;
				PH7_DelimitNestedTokens(&pGen->pIn[1],pGen->pEnd,PH7_TK_OSB,PH7_TK_CSB,&pClose);
				if( pClose >= pGen->pEnd ){
					/* a `[` with no closer in the slice is refused when extracted,
					 * but a body read before it speaks first (`[ list $b ] ] = [ 1
					 * , 2 ]`, cut at the comma) */
					rc = PH7_ExprProbeBodiesBefore(&(*pGen),(ph7_expr_node **)SySetBasePtr(pExprNode),
						(sxi32)SySetUsed(pExprNode));
					if( rc != SXRET_OK ){
						return rc;
					}
				}
			}
			pGen->pExprSeen = pExprNode;
			rc = ExprExtractNode(&(*pGen),&pNode,iLastWasTerm,bAfterMemberOp);
			if( rc != SXRET_OK ){
				return rc;
			}
			if( pNode->xCode == PH7_CompileLiteral && pNode->pEnd == &pNode->pStart[1]
			 && (pNode->pStart->nType & PH7_TK_KEYWORD)
			 && (pNode->pStart->nType & PH7_TK_MEMBER_NAME) == 0
			 && SX_PTR_TO_INT(pNode->pStart->pUserData) == PH7_TKWRD_STATIC ){
				/* php's grammar takes a bare `static` in an expression in three
				 * places only: before `::`, and as the class of `new` and of
				 * `instanceof` (the closure forms were taken above). Anywhere else
				 * its parser names the token after it and asks for the `::` --
				 * `$x = static;` is a parse error there, where this went on to run
				 * and failed at runtime on an undefined constant "static". */
				int bOk = 0;
				if( iLastWasTerm ){
					/* `$g static = …`: right after an operand it is the second of two
					 * side by side, and php names the `static` itself */
					rc = PH7_GenSyntaxError(pGen,pNode->pStart,ExprStrayCloser(pGen));
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OP) ){
					const ph7_expr_op *pOp = (const ph7_expr_op *)pGen->pIn->pUserData;
					bOk = ( pOp && pOp->iOp == EXPR_OP_DC );
				}
				if( !bOk && pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COLON)
				 && ExprAtArgumentStart(pGen,pNode->pStart) ){
					/* `f(static: true)` -- a NAMED ARGUMENT may carry any semi-reserved
					 * word as its label, `static` included, and the label is the
					 * keyword token followed by a single colon (where an argument
					 * opens: `echo static :` wants the `::`). */
					bOk = 1;
				}
				if( !bOk && pPrev && pPrev->pOp
				 && (pPrev->pOp->iOp == EXPR_OP_NEW || pPrev->pOp->iOp == EXPR_OP_INSTOF) ){
					bOk = 1;
				}
				if( !bOk && &pNode->pStart[-1] > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				 && ExprColonIsStray(pGen,&pNode->pStart[-1]) ){
					/* a stray `:` before it is php's error first (`= null : static`) */
					rc = PH7_GenSyntaxError(pGen,&pNode->pStart[-1],
						ExprNoNodeTail(pGen,&pNode->pStart[-1],ExprTokenEndsOperand(&pNode->pStart[-2])));
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( !bOk ){
					rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"::\"");
					SyMemBackendPoolFree(&pGen->pVm->sAllocator,pNode);
					return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			pPrev = pNode;
			/* Determine if this node is a term for short-array disambiguation */
			if( pNode->xCode ){
				/* Node with compile handler: variable, literal, string, array, etc. */
				iLastWasTerm = 1;
			}else if( pNode->pOp ){
				/* Operator node -- but a POSTFIX `++`/`--` (one right after an
				 * operand) closes that operand: an operator follows it, not a
				 * term (`$i++ or print 1`, `$x -- fn`) */
				iLastWasTerm = (pNode->pOp->iOp == EXPR_OP_INCR || pNode->pOp->iOp == EXPR_OP_DECR)
					&& pNode->pStart > (SyToken *)SySetBasePtr(pGen->pTokenSet)
					&& ExprTokenEndsOperand(&pNode->pStart[-1]);
			}else{
				/* Delimiter: ')' and ']' end terms */
				iLastWasTerm = (pNode->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ? 1 : 0;
			}
			/* A keyword in the next node is a member name only right after a member
			 * operator (-> / ?-> / :: — the PH7_OP_MEMBER ops); null in every other
			 * node kind, so this single test covers all branches. */
			bAfterMemberOp = ( pNode->pOp && pNode->pOp->iVmOp == PH7_OP_MEMBER );
			/* Save the extracted node */
			SySetPut(pExprNode,(const void *)&pNode);
			if( pNode->pOp && pNode->pOp->iPrec == 18 && SySetUsed(pExprNode) > 1 ){
				/* A write to a constant is php's error the moment its operator is
				 * read, ahead of anything extracted after it (`P = new class (1)
				 * extends $o {`) */
				const char *zTail = 0;
				sxi32 nSeen = (sxi32)SySetUsed(pExprNode);
				sxi32 iAssign = ExprAssignToTermBefore(&(*pGen),(ph7_expr_node **)SySetBasePtr(pExprNode),nSeen,&zTail);
				if( iAssign == nSeen - 1 ){
					/* (a stray `:` before it was php's error first: `$y : ( 1 = 2 )`) */
					ph7_expr_node **apSeen = (ph7_expr_node **)SySetBasePtr(pExprNode);
					sxi32 iColon = ExprStrayColonBefore(&(*pGen),apSeen,iAssign);
					if( iColon >= 0 ){
						SyToken *pColon = apSeen[iColon]->pStart;
						rc = PH7_GenSyntaxError(&(*pGen),pColon,ExprNoNodeTail(pGen,pColon,
							pColon > (SyToken *)SySetBasePtr(pGen->pTokenSet) && ExprTokenEndsOperand(&pColon[-1])));
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					rc = PH7_ExprProbeBodiesBefore(&(*pGen),apSeen,iAssign);
					if( rc == SXRET_OK ){
						/* (a `( )` holding nothing before it is php's error first:
						 * `$x = ( ) + FOO = 1`) */
						sxi32 k;
						for( k = 0 ; k < iAssign ; ++k ){
							if( PH7_ExprEmptyGroupAt(pGen,apSeen[k]->pStart) ){
								rc = PH7_GenSyntaxError(&(*pGen),&apSeen[k]->pStart[1],0);
								return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
							}
						}
						rc = PH7_GenSyntaxError(&(*pGen),pNode->pStart,zTail);
					}
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			if( pNode->pOp == 0 && pNode->xCode && SySetUsed(pExprNode) > 1 ){
				/* A term right after a term or a closer: two operands side by side
				 * are php's error at the second, ahead of what an extraction after
				 * them refuses (`$s 1 . = 2` names the `1`) -- checked as soon as
				 * they are collected, not only once the tree is built. */
				ph7_expr_node **apSeen = (ph7_expr_node **)SySetBasePtr(pExprNode);
				const ph7_expr_node *pBefore = apSeen[SySetUsed(pExprNode) - 2];
				if( (pBefore->pOp == 0 && pBefore->xCode)
				 || ((pBefore->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) && pBefore->pLeft == 0) ){
					int bInQuesty;
					sxi32 nSeen = (sxi32)SySetUsed(pExprNode);
					sxi32 iAdj = ExprFirstAdjacentOperand(apSeen,nSeen,&bInQuesty);
					const char *zTail = 0;
					if( iAdj >= 0 ){
						zTail = bInQuesty ? 0 : ExprStrayCloser(pGen);
					}else{
						/* ...inside the innermost bracket still open (`f($o Bar`), with the
						 * tail that bracket gives: a call's `)`, a subscript's `]`, none in
						 * a group */
						sxi32 k,iDepth = 0,iOpen = -1;
						for( k = nSeen - 1 ; k >= 0 ; k-- ){
							if( apSeen[k]->xCode == PH7_CompileShortArray || apSeen[k]->xCode == PH7_CompileShortList ){
								continue;
							}
							if( apSeen[k]->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
								iDepth++;
							}else if( (apSeen[k]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB)) && iDepth-- == 0 ){
								iOpen = k;
								break;
							}
						}
						if( iOpen >= 0 && (apSeen[iOpen]->pStart->nType & (PH7_TK_LPAREN|PH7_TK_OSB)) ){
							sxi32 r = ExprFirstAdjacentOperand(&apSeen[iOpen + 1],nSeen - iOpen - 1,&bInQuesty);
							if( r >= 0 ){
								const ph7_expr_node *pCallee = iOpen > 0 ? apSeen[iOpen - 1] : 0;
								int bCallee = pCallee && ( (pCallee->pOp == 0 && pCallee->xCode)
									|| (pCallee->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) );
								if( bCallee && (pCallee->pStart->nType & PH7_TK_KEYWORD)
								 && ( SX_PTR_TO_INT(pCallee->pStart->pUserData) == PH7_TKWRD_EMPTY
								   || SX_PTR_TO_INT(pCallee->pStart->pUserData) == PH7_TKWRD_EVAL ) ){
									/* empty() and eval() take one expression, which goes on in
									 * too many ways for php to list any */
									bCallee = 0;
								}
								if( bCallee && ExprCloneParenUndecided(pGen,apSeen,iOpen,iOpen + 1 + r) ){
									bCallee = 0;   /* (`clone ( $a $b )`) */
								}
								iAdj = iOpen + 1 + r;
								zTail = bInQuesty ? 0
									: (apSeen[iOpen]->pStart->nType & PH7_TK_OSB) ? (bCallee ? "\"]\"" : 0)
									: bCallee ? "\")\"" : 0;
								{
									/* ...after an empty argument before it, in this call or one
									 * nested in it, whose comma php names first (`f( , 1 2 )`,
									 * `f( g( , 1 ) 2 )`) */
									sxi32 aLvl[32];
									sxi32 m,nLvl = 0;
									for( m = iOpen ; m < iAdj ; m++ ){
										const SyToken *pT = apSeen[m]->pStart;
										if( pT->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
											if( nLvl < (sxi32)SX_ARRAYSIZE(aLvl) ){
												aLvl[nLvl] = m;
											}
											nLvl++;
										}else if( pT->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
											nLvl--;
										}else if( (pT->nType & PH7_TK_COMMA) && nLvl > 0 && nLvl <= (sxi32)SX_ARRAYSIZE(aLvl) ){
											sxi32 iAt = aLvl[nLvl-1];
											const ph7_expr_node *pBy = iAt > 0 ? apSeen[iAt - 1] : 0;
											if( (apSeen[iAt]->pStart->nType & PH7_TK_LPAREN)
											 && pBy && ( (pBy->pOp == 0 && pBy->xCode)
											   || (pBy->pStart->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) )
											 && (m == iAt + 1 || (apSeen[m-1]->pStart->nType & PH7_TK_COMMA)) ){
												iAdj = m;
												zTail = m == iAt + 1 ? 0 : "\")\"";
												break;
											}
										}
									}
								}
							}
						}
					}
					if( iAdj >= 0 ){
						/* (a write to a constant before them is refused first, `FOO = 1 2`) */
						sxi32 iAssign = ExprAssignToTermBefore(&(*pGen),apSeen,iAdj,&zTail);
						sxi32 iColon;
						if( iAssign >= 0 ){
							iAdj = iAssign;
						}else{
							/* (...as is a by-ref source that is no variable, `$s = & 1 $o`) */
							iAssign = ExprRefSourceRefusedBefore(&(*pGen),apSeen,iAdj,&zTail);
							if( iAssign >= 0 ){
								iAdj = iAssign;
							}
						}
						iColon = ExprStrayColonBefore(&(*pGen),apSeen,iAdj);
						if( iColon >= 0 ){
							/* (`f ( : a 1`: the colon no `?` opened is php's error first) */
							iAdj = iColon;
							zTail = ExprNoNodeTail(pGen,apSeen[iColon]->pStart,ExprTokenEndsOperand(&apSeen[iColon]->pStart[-1]));
						}else if( (iAssign < 0 || zTail == 0) && ExprIncDecAwaitsVariable(apSeen,iAdj) ){
							/* (`--X 1`: the prefix step still wants a variable) */
							zTail = "\"->\" or \"?->\" or \"[\"";
						}
						{
							/* (a member name's braces holding nothing are php's error
							 * first: `$o -> { } $m`) */
							SyToken *pT;
							for( pT = apSeen[0]->pStart ; &pT[2] < apSeen[iAdj]->pStart ; pT++ ){
								if( GenStateTokIsArrowOrDc(pT) && (pT[1].nType & PH7_TK_OCB) && (pT[2].nType & PH7_TK_CCB) ){
									rc = PH7_GenSyntaxError(&(*pGen),&pT[2],0);
									return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
								}
							}
						}
						rc = PH7_ExprProbeBodiesBefore(&(*pGen),apSeen,iAdj);
						if( rc == SXRET_OK ){
							rc = ExprProbeParensBefore(&(*pGen),apSeen,iAdj);
						}
						if( rc == SXRET_OK ){
							rc = PH7_GenSyntaxError(&(*pGen),apSeen[iAdj]->pStart,zTail);
						}
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
			}
			if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_INSTOF && pNode->pLeft == 0 ){
				const char *zWant;
				SyToken *pBad = ExprInstanceofRefuses(&(*pGen),pGen->pIn,&zWant);
				if( pBad ){
					/* ...after two operands side by side ahead of it (`$o Bar
					 * instanceof instanceof`), which php's parser met first */
					ph7_expr_node **apSeen = (ph7_expr_node **)SySetBasePtr(pExprNode);
					int bInQuesty;
					sxi32 iAdj = ExprFirstAdjacentOperand(apSeen,(sxi32)SySetUsed(pExprNode),&bInQuesty);
					if( iAdj >= 0 ){
						pBad = apSeen[iAdj]->pStart;
						zWant = bInQuesty ? 0 : ExprStrayCloser(pGen);
					}
					rc = PH7_GenSyntaxError(&(*pGen),pBad,zWant);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
		}
	}
	if( pStray == 0 && pGen->pIn >= pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
	 && PH7_GenAttrKeyedTo(pGen,pGen->pEnd) ){
		/* ...and one keyed to the expression's end, after its last token
		 * (`$x = #[A];`, `f(1 #[A])`) */
		rc = ExprAttrTargetRefused(pGen,pGen->pEnd);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	if( SySetUsed(pExprNode) < 1 ){
		/* Empty expression [i.e: A semi-colon;] */
		*ppRoot = 0;
		return pStray ? ExprStrayToken(pGen,pStray,iStrayTerm) : SXRET_OK;
	}
	/* Tree building CONSUMES its array -- every slot it folds into a tree, and
	 * every delimiter a fold swallows, is nulled -- so it cannot run on the set
	 * that OWNS the nodes (PH7_ExprFreeTree). It gets a copy, and the copy dies
	 * here: nothing downstream reads it, because a fold copies the node POINTER
	 * into pLeft/pRight/pCond or into the operator's aNodeArgs. An expression of
	 * up to EXPR_STACK_NODES tokens -- which is nearly all of them -- borrows the
	 * copy from this frame and allocates nothing at all. */
	nNode = SySetUsed(pExprNode);
	apNode = aStack;
	if( nNode > EXPR_STACK_NODES ){
		apNode = (ph7_expr_node **)SyMemBackendPoolAlloc(&pGen->pVm->sAllocator,
			nNode * sizeof(ph7_expr_node *));
		if( apNode == 0 ){
			*ppRoot = 0;
			return SXERR_MEM;
		}
	}
	SyMemcpy(SySetBasePtr(pExprNode),(void *)apNode,nNode * sizeof(ph7_expr_node *));
	/* Make sure we are dealing with valid nodes */
	if( pStray ){
		/* the part before a stray token ends AT it: an operand or a closer still
		 * wanted is wanted there */
		pSaveEnd = pGen->pEnd;
		pGen->pEnd = pStray;
	}
	rc = ExprVerifyNodes(&(*pGen),apNode,(sxi32)nNode);
	if( rc == SXRET_OK ){
		/* Build the tree */
		rc = ExprMakeTree(&(*pGen),apNode,(sxi32)nNode);
	}
	if( pStray ){
		pGen->pEnd = pSaveEnd;
		if( rc == SXRET_OK && bStrayWord ){
			/* the word's extraction says what php says about it */
			ph7_expr_node *pWord = 0;
			pGen->pIn = pStray;
			pGen->pExprSeen = 0;   /* (a lone word: no colon of its own before it) */
			rc = ExprExtractNode(&(*pGen),&pWord,0,0);
			if( rc == SXRET_OK ){
				SySetPut(pExprNode,(const void *)&pWord);   /* freed with the others */
				rc = ExprStrayToken(pGen,pStray,0);
			}
		}else if( rc == SXRET_OK ){
			/* ...after the bodies of any match, closure or anonymous class before
			 * it, which the tree took whole (`match (1) { , } default`) */
			rc = PH7_ExprProbeBodiesBefore(&(*pGen),(ph7_expr_node **)SySetBasePtr(pExprNode),(sxi32)SySetUsed(pExprNode));
			if( rc == SXRET_OK ){
				rc = ExprStrayToken(pGen,pStray,iStrayTerm);
			}
		}
	}
	/* On a syntax error the nodes stay where they are: the extraction set still
	 * holds every one of them and the caller releases it. */
	*ppRoot = (rc == SXRET_OK) ? apNode[0] : 0;
	if( apNode != aStack ){
		SyMemBackendPoolFree(&pGen->pVm->sAllocator,apNode);
	}
	return rc;
}
