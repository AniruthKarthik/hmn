import org.antlr.v4.runtime.*;

public class Main {
    public static void main(String[] args) throws Exception {

        CharStream input = CharStreams.fromFileName("input.txt");

        PANLexer lexer = new PANLexer(input);
        CommonTokenStream tokens = new CommonTokenStream(lexer);

        PANParser parser = new PANParser(tokens);
        parser.program();

        for (Token token : tokens.getTokens()) {
            if (token.getType() == PANLexer.PAN_NUMBER) {
                System.out.println(token.getText() + " : VALID PAN");
            } else if (token.getType() == PANLexer.INVALID) {
                System.out.println(token.getText() + " : INVALID PAN");
            }
        }
    }
}
