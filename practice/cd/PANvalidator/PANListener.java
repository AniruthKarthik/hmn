// Generated from PAN.g4 by ANTLR 4.13.2
import org.antlr.v4.runtime.tree.ParseTreeListener;

/**
 * This interface defines a complete listener for a parse tree produced by
 * {@link PANParser}.
 */
public interface PANListener extends ParseTreeListener {
	/**
	 * Enter a parse tree produced by {@link PANParser#program}.
	 * @param ctx the parse tree
	 */
	void enterProgram(PANParser.ProgramContext ctx);
	/**
	 * Exit a parse tree produced by {@link PANParser#program}.
	 * @param ctx the parse tree
	 */
	void exitProgram(PANParser.ProgramContext ctx);
	/**
	 * Enter a parse tree produced by {@link PANParser#pan}.
	 * @param ctx the parse tree
	 */
	void enterPan(PANParser.PanContext ctx);
	/**
	 * Exit a parse tree produced by {@link PANParser#pan}.
	 * @param ctx the parse tree
	 */
	void exitPan(PANParser.PanContext ctx);
}