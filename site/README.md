# CrossDesk site

Static landing page for `crossdesk.pages.dev` (Cloudflare Pages). No build step.

```sh
# Preview
python -m http.server 8787 -d site

# Deploy
npx wrangler pages deploy site --project-name crossdesk --branch main
```

App screenshots in `assets/app-*.webp` were captured from the Windows Postcard release with demo ID/password values.
