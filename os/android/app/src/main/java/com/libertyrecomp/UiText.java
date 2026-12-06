package com.libertyrecomp;

import android.content.Context;
import android.content.res.Configuration;
import android.widget.Toast;

import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.regex.Pattern;

final class UiText {
    private static final class Catalog {
        final Map<String,String> translations;
        final Pattern phrases;
        Catalog(Map<String,String> translations,Pattern phrases){this.translations=translations;this.phrases=phrases;}
    }
    private static volatile Catalog arabicCatalog;

    static String translate(Context context, String value) {
        Configuration configuration = context.getResources().getConfiguration();
        Locale locale = configuration.getLocales().isEmpty()
                ? Locale.getDefault() : configuration.getLocales().get(0);
        if (!"ar".equals(locale.getLanguage()) || value == null || value.isEmpty()) return value;

        Catalog catalog = arabicCatalog;
        if (catalog == null) {
            synchronized (UiText.class) {
                catalog = arabicCatalog;
                if (catalog == null) {
                    String[] english = context.getResources().getStringArray(R.array.launcher_english);
                    String[] arabic = context.getResources().getStringArray(R.array.launcher_arabic);
                    if (english.length != arabic.length) {
                        throw new IllegalStateException("Arabic launcher translations do not match the source catalog.");
                    }
                    Map<String,String> translations = new HashMap<>(english.length);
                    List<String> phrases = new ArrayList<>(english.length);
                    for (int i = 0; i < english.length; i++) {
                        translations.put(english[i].toLowerCase(Locale.ROOT),arabic[i]);
                        phrases.add(english[i]);
                    }
                    Collections.sort(phrases,(left,right)->Integer.compare(right.length(),left.length()));
                    StringBuilder expression=new StringBuilder("(?<![\\p{L}\\p{N}])(?:");
                    for(int i=0;i<phrases.size();i++){
                        if(i>0)expression.append('|');
                        expression.append(Pattern.quote(phrases.get(i)));
                    }
                    expression.append(")(?![\\p{L}\\p{N}])");
                    catalog=new Catalog(translations,Pattern.compile(expression.toString(),Pattern.CASE_INSENSITIVE|Pattern.UNICODE_CASE));
                    arabicCatalog=catalog;
                }
            }
        }

        String exact=catalog.translations.get(value.toLowerCase(Locale.ROOT));
        if(exact!=null)return exact;
        java.util.regex.Matcher matcher=catalog.phrases.matcher(value);
        StringBuffer translated=new StringBuffer();
        while(matcher.find()){
            matcher.appendReplacement(translated,java.util.regex.Matcher.quoteReplacement(catalog.translations.get(matcher.group().toLowerCase(Locale.ROOT))));
        }
        matcher.appendTail(translated);
        return translated.toString();
    }

    static void toast(Context context, String message, int duration) {
        Toast.makeText(context, translate(context, message), duration).show();
    }

    private UiText() {}
}
