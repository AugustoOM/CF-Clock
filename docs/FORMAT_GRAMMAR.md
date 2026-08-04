# CF-Clock format grammar

This grammar was specified for CF-Clock and is not a transcription of a legacy
clock format. A template is a sequence of literal text and brace-delimited
fields. Literal braces are escaped as `{{` and `}}`.

```text
template      := (literal | escaped-brace | field)*
field         := "{" field-name (":" presentation)? "}"
presentation  := "2" | "4" | "short" | "long"
```

Fields:

- `{time}` and `{date}` use the injected locale conventions.
- `{hour}`, `{hour24}`, `{hour12}`, `{minute}`, `{second}`, `{day}` accept `:2`.
- `{month}` accepts `:2`, `:short`, or `:long`.
- `{year}` accepts `:2` or `:4`.
- `{weekday}` accepts `:short` or `:long`.
- `{ampm}` and `{timezone}` do not accept a presentation.

Parsing is case-sensitive and bounded to 4,096 input characters, 512 syntax
nodes, and 16,384 output characters. Unknown fields and invalid presentations
are errors with source positions; they are never silently interpreted.
