/*  Copyright 2008-2026 Carsten Elton Sorensen and contributors

    This file is part of ASMotor.

    ASMotor is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    ASMotor is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with ASMotor.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <stdbool.h>

#include "errors.h"
#include "expression.h"
#include "lexer_context.h"
#include "parse.h"
#include "parse_expression.h"
#include "tokens.h"

#include "rc8_parse.h"

/* Low/high byte operand prefix notation, ported from the motor6502 backend:
   `<expr` is the low byte of expr, `>expr` the high byte.  Accepted on
   immediate operands only; inside an expression `<` and `>` remain
   priority-2 comparisons, so `a > b` still compares.  The 6502's `<>` swap
   and `^` bank forms are not ported: the RC800 has no banks, and there are
   no pair immediates to swap. */
SExpression*
rc8_ExpressionSU16(void) {
	SExpression* expr = NULL;

	if (lex_Context->token.id == T_OP_LESS_THAN) {
		parse_GetToken();
		SExpression* operand = parse_Expression(2);
		if (operand == NULL)
			return NULL;
		expr = expr_And(operand, expr_Const(0xFF));
	} else if (lex_Context->token.id == T_OP_GREATER_THAN) {
		parse_GetToken();
		SExpression* operand = parse_Expression(2);
		if (operand == NULL)
			return NULL;
		expr = expr_And(expr_Asr(operand, expr_Const(8)), expr_Const(0xFF));
	} else {
		expr = parse_Expression(2);
	}

	if (expr == NULL)
		return NULL;

	expr = expr_CheckRange(expr, -32768, 65535);
	if (expr == NULL)
		err_Error(ERROR_OPERAND_RANGE);

	return expr;
}

SExpression*
rc8_ParseFunction(void) {
	switch (lex_Context->token.id) {
		default:
			return NULL;
	}
}

bool
rc8_ParseInstruction(void) {
	if (rc8_ParseIntegerInstruction())
		return true;

	return false;
}
