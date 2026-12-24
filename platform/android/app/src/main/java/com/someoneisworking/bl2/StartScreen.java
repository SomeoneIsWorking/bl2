package com.someoneisworking.bl2;

import android.content.Context;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.ProgressBar;

import java.io.File;

/** The game's own splash picture over a moving bar, from the app's start to the game's first picture. */
final class StartScreen extends FrameLayout {
    private static final int BAR_WIDTH_DP = 240;
    private static final int BAR_BOTTOM_DP = 12;
    private static final long FADE_MS = 300;

    /** @param picture the player's own file; without it the bar stands alone */
    StartScreen(Context context, File picture) {
        super(context);
        setBackgroundColor(Color.BLACK);
        ImageView image = new ImageView(context);
        image.setScaleType(ImageView.ScaleType.FIT_CENTER);
        image.setImageBitmap(BitmapFactory.decodeFile(picture.getAbsolutePath()));
        addView(image, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));
        ProgressBar bar = new ProgressBar(context, null, android.R.attr.progressBarStyleHorizontal);
        bar.setIndeterminate(true);
        float density = getResources().getDisplayMetrics().density;
        LayoutParams place = new LayoutParams(Math.round(BAR_WIDTH_DP * density), LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        place.bottomMargin = Math.round(BAR_BOTTOM_DP * density);
        addView(bar, place);
    }

    void leave() {
        animate().alpha(0).setDuration(FADE_MS).withEndAction(() -> {
            if (getParent() instanceof ViewGroup) {
                ((ViewGroup) getParent()).removeView(this);
            }
        });
    }
}
