package site.multitap.piccolo;

import android.content.Context;
import android.view.SurfaceHolder;
import android.widget.RelativeLayout;

import org.libsdl.app.SDLSurface;

// SDL's surface, for FULLSCREEN TYPE > NATIVE PANEL (PiccoloActivity): with a fixed
// buffer size (SurfaceHolder.setFixedSize) the surface's size is the buffer's,
// but touches still come in the view's pixels. SDL turns a touch into 0..1 by
// the surface size it was told (mWidth / mHeight), so those go back to the
// view's size: a touch lands where the finger is whatever the buffer. SDL's
// window size stays the buffer's (piccolo draws and scales its UI at it).
// Mouse pointers are not corrected: with a fixed size they sit off by its
// factor (a mouse on the SHIELD Portable is rare; Andrés, 2026-12-04).
public class PiccoloSurface extends SDLSurface {
    public PiccoloSurface(Context context) {
        super(context);
        // Fill the parent whatever the buffer's size: a SurfaceView with
        // SDL's default (wrap content) measures itself to setFixedSize's
        // size, which shrank it on the X1.
        setLayoutParams(new RelativeLayout.LayoutParams(RelativeLayout.LayoutParams.MATCH_PARENT,
                                                        RelativeLayout.LayoutParams.MATCH_PARENT));
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        super.surfaceChanged(holder, format, width, height);
        if (getWidth() > 0 && getHeight() > 0) {
            mWidth = getWidth();
            mHeight = getHeight();
        }
    }

    // The view turned or was resized: a fixed size follows the layout
    // (applyNativePanel bases it on the parent's size and does nothing when
    // nothing changed, so this can't loop).
    @Override
    protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        super.onSizeChanged(width, height, oldWidth, oldHeight);
        final Context context = getContext();
        if (context instanceof PiccoloActivity) {
            post(new Runnable() {
                @Override
                public void run() {
                    ((PiccoloActivity) context).applyNativePanel();
                }
            });
        }
    }
}
